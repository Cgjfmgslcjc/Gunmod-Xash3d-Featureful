package su.xash.featureful;

import android.content.ContentResolver;
import android.net.Uri;
import android.os.ParcelFileDescriptor;

import java.io.BufferedInputStream;
import java.io.DataInputStream;
import java.io.EOFException;
import java.io.FileInputStream;
import java.io.IOException;
import java.nio.channels.FileChannel;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * Random-access GMR v1 snapshot reader and timeline interpolator.
 *
 * This class reconstructs recorded GameDLL entity state only. It deliberately
 * does not call into Xash3D or claim to render a scene.
 */
final class GmrPlayback {
    private static final String[] STRINGS = {
        "classname", "globalname", "model", "viewmodel", "weaponmodel", "team",
        "target", "targetname", "netname", "message", "noise", "noise1",
        "noise2", "noise3"
    };
    private static final String[] INTEGERS = {
        "modelindex", "fixangle", "movetype", "solid", "skin", "body", "effects",
        "sequence", "gaitsequence", "rendermode", "renderfx", "deadflag", "weapons",
        "spawnflags", "flags", "colormap", "waterlevel", "watertype", "button",
        "impulse", "playerclass", "weaponanim", "pushmsec", "bInDuck",
        "flTimeStepSound", "flSwimTime", "flDuckTime", "iStepLeft", "gamestate",
        "oldbuttons", "groupinfo", "iuser1", "iuser2", "iuser3", "iuser4"
    };
    private static final String[] VECTORS = {
        "origin", "oldorigin", "velocity", "basevelocity", "clbasevelocity",
        "movedir", "angles", "avelocity", "punchangle", "v_angle", "endpos",
        "startpos", "absmin", "absmax", "mins", "maxs", "size", "view_ofs",
        "rendercolor", "vuser1", "vuser2", "vuser3", "vuser4"
    };
    private static final String[] FLOATS = {
        "impacttime", "starttime", "idealpitch", "pitch_speed", "ideal_yaw",
        "yaw_speed", "ltime", "nextthink", "gravity", "friction", "frame",
        "animtime", "framerate", "scale", "renderamt", "health", "frags",
        "takedamage", "max_health", "teleport_time", "armortype", "armorvalue",
        "dmg_take", "dmg_save", "dmg", "dmgtime", "speed", "air_finished",
        "pain_finished", "radsuit_finished", "maxspeed", "fov", "flFallVelocity",
        "fuser1", "fuser2", "fuser3", "fuser4"
    };
    private static final int[] INTERPOLATED_VECTORS = {0, 1, 2, 3, 6, 7, 8, 9, 17, 18};
    private static final int[] ANGLE_VECTORS = {6, 7, 8, 9};
    private static final int[] INTERPOLATED_FLOATS = {10, 11, 12, 13, 14};

    static final class Entity {
        final int index;
        final long serial;
        final String[] strings;
        final int[] integers;
        final float[][] vectors;
        final float[] floats;
        final byte[] controller = new byte[4];
        final byte[] blending = new byte[2];
        final int[] referenceIndices = new int[10];
        final long[] referenceSerials = new long[10];

        Entity(int index, long serial, String[] strings, int[] integers,
               float[][] vectors, float[] floats) {
            this.index=index; this.serial=serial; this.strings=strings;
            this.integers=integers; this.vectors=vectors; this.floats=floats;
        }

        Entity interpolatedWith(Entity next, float alpha) {
            Entity out = new Entity(index, serial, strings.clone(), integers.clone(),
                copyVectors(vectors), floats.clone());
            for (int i:INTERPOLATED_VECTORS) {
                boolean angle = contains(ANGLE_VECTORS, i);
                for (int axis=0;axis<3;axis++) {
                    float a=vectors[i][axis], b=next.vectors[i][axis];
                    out.vectors[i][axis] = angle ? lerpAngle(a,b,alpha) : lerp(a,b,alpha);
                }
            }
            for (int i:INTERPOLATED_FLOATS)
                out.floats[i]=lerp(floats[i],next.floats[i],alpha);
            System.arraycopy(controller,0,out.controller,0,controller.length);
            System.arraycopy(blending,0,out.blending,0,blending.length);
            System.arraycopy(referenceIndices,0,out.referenceIndices,0,referenceIndices.length);
            System.arraycopy(referenceSerials,0,out.referenceSerials,0,referenceSerials.length);
            return out;
        }
    }

    static final class Scene {
        final double time;
        final double sampleTime;
        final String map;
        final long frameIndex;
        final float interpolation;
        final List<Entity> entities;

        Scene(double time,double sampleTime,String map,long frameIndex,
              float interpolation,List<Entity> entities) {
            this.time=time; this.sampleTime=sampleTime; this.map=map;
            this.frameIndex=frameIndex; this.interpolation=interpolation;
            this.entities=entities;
        }
    }

    private static final class Snapshot {
        final long index;
        final float serverTime;
        final List<Entity> entities;
        Snapshot(long index,float serverTime,List<Entity> entities) {
            this.index=index; this.serverTime=serverTime; this.entities=entities;
        }
    }

    private final ContentResolver resolver;
    private final Uri uri;
    private final List<GmrActivity.Frame> frames;
    private final LinkedHashMap<Integer,Snapshot> cache = new LinkedHashMap<>();

    GmrPlayback(ContentResolver resolver, Uri uri, List<GmrActivity.Frame> frames) {
        this.resolver=resolver; this.uri=uri; this.frames=frames;
    }

    synchronized Scene sceneAt(double timelineTime) throws IOException {
        if (frames.isEmpty()) throw new IOException("GMR 没有可回放帧");
        int lo=0, hi=frames.size()-1, pos=-1;
        while(lo<=hi) {
            int mid=(lo+hi) >>> 1;
            if(frames.get(mid).time<=timelineTime) { pos=mid; lo=mid+1; }
            else hi=mid-1;
        }
        pos=Math.max(0,Math.min(pos,frames.size()-1));
        GmrActivity.Frame leftMeta=frames.get(pos);
        Snapshot left=readSnapshot(pos);
        if(pos+1>=frames.size() || timelineTime<=frames.get(0).time) {
            return scene(timelineTime,leftMeta,left,0f,left.entities);
        }

        GmrActivity.Frame rightMeta=frames.get(pos+1);
        if(!leftMeta.map.equals(rightMeta.map) || rightMeta.time<=leftMeta.time)
            return scene(timelineTime,leftMeta,left,0f,left.entities);

        float alpha=(float)Math.max(0.0,Math.min(1.0,
            (timelineTime-leftMeta.time)/(rightMeta.time-leftMeta.time)));
        Snapshot right=readSnapshot(pos+1);
        Map<Long,Entity> rightByIdentity=new LinkedHashMap<>();
        for(Entity e:right.entities) rightByIdentity.put(identity(e.index,e.serial),e);
        ArrayList<Entity> result=new ArrayList<>(left.entities.size());
        for(Entity e:left.entities) {
            Entity following=rightByIdentity.get(identity(e.index,e.serial));
            result.add(following==null ? e : e.interpolatedWith(following,alpha));
        }
        return scene(timelineTime,leftMeta,left,alpha,result);
    }

    synchronized void clearCache() { cache.clear(); }

    private Scene scene(double time,GmrActivity.Frame meta,Snapshot snapshot,
                        float alpha,List<Entity> entities) {
        return new Scene(time,meta.time,meta.map,snapshot.index,alpha,entities);
    }

    private Snapshot readSnapshot(int position) throws IOException {
        Snapshot found=cache.get(position);
        if(found!=null) return found;
        GmrActivity.Frame meta=frames.get(position);
        ParcelFileDescriptor pfd=resolver.openFileDescriptor(uri,"r");
        if(pfd==null) throw new IOException("无法重新打开 GMR 文件");
        try (ParcelFileDescriptor.AutoCloseInputStream file =
                 new ParcelFileDescriptor.AutoCloseInputStream(pfd)) {
            FileChannel channel=file.getChannel();
            channel.position(meta.byteOffset);
            DataInputStream in=new DataInputStream(new BufferedInputStream(
                java.nio.channels.Channels.newInputStream(channel),64*1024));
            if(!"FRAM".equals(readTag(in))) throw new IOException("帧索引偏移无效");
            long index=u64(in); float serverTime=f32(in); f32(in);
            long count=u32(in);
            if(index!=meta.index || count!=meta.entityCount || count>1_000_000L)
                throw new IOException("GMR 帧索引与文件内容不一致");
            ArrayList<Entity> entities=new ArrayList<>((int)count);
            for(int i=0;i<(int)count;i++) entities.add(readEntity(in));
            Snapshot snapshot=new Snapshot(index,serverTime,entities);
            cache.put(position,snapshot);
            while(cache.size()>2) {
                Integer eldest=cache.keySet().iterator().next();
                cache.remove(eldest);
            }
            return snapshot;
        }
    }

    private static Entity readEntity(DataInputStream in) throws IOException {
        int index=(int)u32(in); long serial=u32(in);
        String[] strings=new String[STRINGS.length];
        for(int i=0;i<strings.length;i++) strings[i]=readString(in);
        int[] integers=new int[INTEGERS.length];
        for(int i=0;i<integers.length;i++) integers[i]=(int)u32(in);
        float[][] vectors=new float[VECTORS.length][3];
        for(int i=0;i<vectors.length;i++)
            for(int j=0;j<3;j++) vectors[i][j]=f32(in);
        float[] floats=new float[FLOATS.length];
        for(int i=0;i<floats.length;i++) floats[i]=f32(in);
        Entity e=new Entity(index,serial,strings,integers,vectors,floats);
        in.readFully(e.controller); in.readFully(e.blending);
        for(int i=0;i<e.referenceIndices.length;i++) {
            e.referenceIndices[i]=(int)u32(in);
            e.referenceSerials[i]=u32(in);
        }
        return e;
    }

    private static String readTag(DataInputStream in) throws IOException {
        byte[] b=new byte[4]; in.readFully(b); return new String(b,StandardCharsets.US_ASCII);
    }
    private static String readString(DataInputStream in) throws IOException {
        int length=u16(in); byte[] b=new byte[length]; in.readFully(b);
        return new String(b,StandardCharsets.UTF_8);
    }
    private static int u16(DataInputStream in) throws IOException {
        return in.readUnsignedByte() | (in.readUnsignedByte()<<8);
    }
    private static long u32(DataInputStream in) throws IOException {
        return (long)in.readUnsignedByte() |
            ((long)in.readUnsignedByte()<<8) |
            ((long)in.readUnsignedByte()<<16) |
            ((long)in.readUnsignedByte()<<24);
    }
    private static long u64(DataInputStream in) throws IOException {
        long low=u32(in), high=u32(in); return low | (high<<32);
    }
    private static float f32(DataInputStream in) throws IOException {
        return Float.intBitsToFloat((int)u32(in));
    }
    private static float lerp(float a,float b,float t) { return a+(b-a)*t; }
    private static float lerpAngle(float a,float b,float t) {
        float delta=((b-a+180f)%360f+360f)%360f-180f;
        float value=((a+delta*t)%360f+360f)%360f;
        return value>180f ? value-360f : value;
    }
    private static boolean contains(int[] values,int target) {
        for(int value:values) if(value==target) return true;
        return false;
    }
    private static long identity(int index,long serial) {
        return (((long)index)<<32) | (serial & 0xffffffffL);
    }
    private static float[][] copyVectors(float[][] source) {
        float[][] copy=new float[source.length][];
        for(int i=0;i<source.length;i++) copy[i]=source[i].clone();
        return copy;
    }
}
