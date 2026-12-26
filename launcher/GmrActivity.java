package su.xash.featureful;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.graphics.Color;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.Spinner;
import android.widget.TextView;
import java.io.BufferedInputStream;
import java.io.DataInputStream;
import java.io.EOFException;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Locale;

public final class GmrActivity extends Activity {
    private static final int REQUEST_GMR = 7301;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final ArrayList<Frame> frames = new ArrayList<>();
    private TextView status, details, clock;
    private SeekBar timeline;
    private Button playButton;
    private boolean playing;
    private long lastTick;
    private double playhead, duration;
    private Runnable ticker;
    private String mapName = "";
    private GmrPlayback playback;

    static final class Frame {
        final long index, byteOffset;
        final int entityCount;
        final float serverTime, frameTime;
        final double time;
        final String map;
        Frame(long i, float s, float f, double t, String m, long offset, int count) {
            index=i; serverTime=s; frameTime=f; time=t; map=m;
            byteOffset=offset; entityCount=count;
        }
    }

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().setStatusBarColor(Color.rgb(5,5,5));
        getWindow().setNavigationBarColor(Color.rgb(5,5,5));
        buildUi();
        showEmpty();
    }

    private int dp(float v) {
        return (int)(v * getResources().getDisplayMetrics().density + 0.5f);
    }

    private TextView text(String value, int size, int color) {
        TextView v = new TextView(this);
        v.setText(value); v.setTextSize(size); v.setTextColor(color);
        v.setPadding(0, dp(7), 0, dp(7));
        return v;
    }

    private void buildUi() {
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(dp(22), dp(20), dp(22), dp(20));
        root.setBackgroundColor(Color.rgb(5,5,5));
        root.addView(text("GUNMOD  /  REPLAY", 12, Color.LTGRAY));
        TextView heading = text("录像管理", 30, Color.WHITE);
        heading.setPadding(0, dp(8), 0, dp(12)); root.addView(heading);
        status = text("尚未打开录像文件", 14, Color.rgb(190,190,190)); root.addView(status);
        details = text("GMR v1 · 状态录像", 13, Color.rgb(150,150,150)); root.addView(details);

        Button open = new Button(this);
        open.setText("打开 .gmr 文件"); open.setOnClickListener(v -> chooseFile());
        root.addView(open, new LinearLayout.LayoutParams(-1, dp(50)));

        clock = text("00:00.000 / 00:00.000", 14, Color.WHITE);
        clock.setGravity(Gravity.CENTER_HORIZONTAL); root.addView(clock);
        timeline = new SeekBar(this); timeline.setMax(10000); timeline.setEnabled(false);
        timeline.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar bar, int p, boolean user) {
                if (user && duration > 0) { playhead=duration*p/10000.0; updateClock(); }
            }
            @Override public void onStartTrackingTouch(SeekBar bar) { pause(); }
            @Override public void onStopTrackingTouch(SeekBar bar) { updateClock(); }
        });
        root.addView(timeline);

        LinearLayout controls = new LinearLayout(this);
        controls.setOrientation(LinearLayout.HORIZONTAL);
        Button back = new Button(this); back.setText("−5s"); back.setOnClickListener(v -> seekBy(-5));
        playButton = new Button(this); playButton.setText("播放");
        playButton.setOnClickListener(v -> { if (playing) pause(); else play(); });
        Button forward = new Button(this); forward.setText("+5s"); forward.setOnClickListener(v -> seekBy(5));
        controls.addView(back, new LinearLayout.LayoutParams(0, dp(48), 1));
        controls.addView(playButton, new LinearLayout.LayoutParams(0, dp(48), 2));
        controls.addView(forward, new LinearLayout.LayoutParams(0, dp(48), 1));
        root.addView(controls);

        TextView exportTitle = text("视频导出参数", 18, Color.WHITE);
        exportTitle.setPadding(0, dp(18), 0, dp(4)); root.addView(exportTitle);
        root.addView(text("导出帧率独立于录像帧率；输出尺寸独立于游戏运行分辨率。", 12, Color.LTGRAY));
        Spinner fps = new Spinner(this);
        ArrayAdapter<String> fpsAdapter = new ArrayAdapter<>(this,
            android.R.layout.simple_spinner_item, new String[]{"30 FPS", "60 FPS", "120 FPS"});
        fpsAdapter.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        fps.setAdapter(fpsAdapter); root.addView(fps, new LinearLayout.LayoutParams(-1, dp(48)));

        LinearLayout sizeRow = new LinearLayout(this);
        sizeRow.setOrientation(LinearLayout.HORIZONTAL);
        EditText width = new EditText(this); width.setSingleLine(true); width.setHint("输出宽度"); width.setInputType(2);
        EditText height = new EditText(this); height.setSingleLine(true); height.setHint("输出高度"); height.setInputType(2);
        sizeRow.addView(width, new LinearLayout.LayoutParams(0, dp(52), 1));
        sizeRow.addView(height, new LinearLayout.LayoutParams(0, dp(52), 1));
        root.addView(sizeRow);
        root.addView(text("当前阶段：GMR 文件解析与时间轴索引。画面回放和 FFmpeg 编码将在 Xash3D 渲染帧接口接通后启用。", 12, Color.rgb(170,170,170)));

        android.widget.ScrollView scroll = new android.widget.ScrollView(this);
        scroll.addView(root); setContentView(scroll);
    }

    private void showEmpty() {
        status.setText("尚未打开录像文件");
        details.setText("支持 GMR v1；未正常结束的文件也会尽量读取完整帧。");
        timeline.setEnabled(false); playButton.setEnabled(false);
    }

    private void chooseFile() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE); i.setType("*/*");
        i.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
        startActivityForResult(i, REQUEST_GMR);
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != REQUEST_GMR || result != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        try { getContentResolver().takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION); }
        catch (SecurityException ignored) {}
        pause();
        status.setText("正在扫描 GMR 文件…");
        timeline.setEnabled(false); playButton.setEnabled(false);
        new Thread(() -> {
            GmrSummary summary = null;
            GmrPlayback parsedPlayback = null;
            Exception failure = null;
            try (InputStream in = getContentResolver().openInputStream(uri)) {
                if (in == null) throw new IOException("无法读取所选文件");
                summary = GmrParser.scan(in);
                if (summary.frames.isEmpty()) throw new IOException("文件中没有完整的 FRAM 帧");
                parsedPlayback = new GmrPlayback(getContentResolver(), uri, summary.frames);
                GmrPlayback.Scene firstScene = parsedPlayback.sceneAt(0.0);
                if (firstScene.entities.size() != summary.frames.get(0).entityCount)
                    throw new IOException("首帧实体快照数量不一致");
            } catch (Exception e) { failure = e; }
            final GmrSummary parsed = summary;
            final GmrPlayback parsedSceneReader = parsedPlayback;
            final Exception error = failure;
            runOnUiThread(() -> {
                if (error != null) {
                    status.setText("GMR 读取失败");
                    new AlertDialog.Builder(this).setTitle("GMR 读取失败")
                        .setMessage(error.getMessage() == null ? error.toString() : error.getMessage())
                        .setPositiveButton("确定", null).show();
                    return;
                }
                frames.clear(); frames.addAll(parsed.frames);
                playback = parsedSceneReader;
                mapName = parsed.initialMap; duration = frames.get(frames.size()-1).time; playhead=0;
                timeline.setEnabled(true); playButton.setEnabled(true);
                status.setText("已载入：" + frames.size() + " 帧 · " + (parsed.cleanEnd ? "正常结束" : "未正常结束/可恢复"));
                details.setText("地图：" + mapName + "   |   GMR v1   |   " + parsed.mapChanges + " 次地图切换\n首帧实体快照已完成随机读取与解码");
                updateClock();
            });
        }, "gmr-index").start();
    }

    private void seekBy(double delta) {
        if (frames.isEmpty()) return;
        pause(); playhead=Math.max(0, Math.min(duration, playhead+delta));
        timeline.setProgress(duration<=0 ? 0 : (int)(playhead*10000.0/duration)); updateClock();
    }

    private void play() {
        if (frames.isEmpty() || duration<=0) return;
        if (playhead>=duration) playhead=0;
        playing=true; playButton.setText("暂停"); lastTick=System.nanoTime();
        ticker = new Runnable() {
            @Override public void run() {
                if (!playing) return;
                long now=System.nanoTime(); playhead+=(now-lastTick)/1_000_000_000.0; lastTick=now;
                if (playhead>=duration) { playhead=duration; pause(); }
                timeline.setProgress((int)(playhead*10000.0/duration)); updateClock();
                if (playing) handler.postDelayed(this, 33);
            }
        };
        handler.post(ticker);
    }

    private void pause() {
        playing=false; if (ticker!=null) handler.removeCallbacks(ticker);
        if (playButton!=null) playButton.setText("播放");
    }

    private void updateClock() {
        int lo=0, hi=frames.size()-1, selected=-1;
        while (lo<=hi) {
            int mid=(lo+hi) >>> 1;
            if (frames.get(mid).time<=playhead) { selected=mid; lo=mid+1; }
            else hi=mid-1;
        }
        double sample=0; long frame=0; String map=mapName;
        if (selected>=0) {
            Frame f=frames.get(selected); sample=f.time; frame=f.index; map=f.map;
        }
        clock.setText(String.format(Locale.US, "%s / %s", formatTime(playhead), formatTime(duration)));
        if (!frames.isEmpty()) {
            Frame f=selected>=0 ? frames.get(selected) : frames.get(0);
            status.setText("帧 " + frame + " · 地图 " + map + " · 实体 " + f.entityCount + " · 时间 " + formatTime(sample));
        }
    }

    private String formatTime(double seconds) {
        long ms=Math.max(0,(long)(seconds*1000));
        return String.format(Locale.US,"%02d:%02d.%03d",ms/60000,(ms/1000)%60,ms%1000);
    }

    @Override protected void onDestroy() { pause(); super.onDestroy(); }

    private static final class GmrSummary {
        final ArrayList<Frame> frames=new ArrayList<>();
        String initialMap=""; int mapChanges; boolean cleanEnd;
    }

    private static final class GmrParser {
        private static final int[] ENTITY_FIXED_BYTES={35*4,23*12,37*4,4,2,10*8};
        static GmrSummary scan(InputStream source) throws IOException {
            CountingInputStream counted=new CountingInputStream(new BufferedInputStream(source,64*1024));
            DataInputStream in=new DataInputStream(counted);
            byte[] magic=readExact(in,4);
            if(magic[0]!='G'||magic[1]!='M'||magic[2]!='R'||magic[3]!=0) throw new IOException("不是 GMR 文件（文件头不匹配）");
            int version=u16(in); u16(in); long endian=u32(in); u32(in);
            if(version!=1) throw new IOException("暂不支持 GMR 版本 "+version);
            if(endian!=0x01020304L) throw new IOException("GMR 字节序标记错误");
            GmrSummary out=new GmrSummary(); String currentMap=readString(in); out.initialMap=currentMap;
            double elapsed=0; boolean haveFrame=false;
            while(true) {
                byte[] tag;
                try { tag=readExact(in,4); } catch(EOFException end) { break; }
                String chunk=new String(tag,StandardCharsets.US_ASCII);
                try {
                if("FRAM".equals(chunk)) {
                    long chunkOffset=counted.count-4;
                    long index=u64(in); float serverTime=f32(in); float frameTime=f32(in); long count=u32(in);
                    if(count>1_000_000L) throw new IOException("实体数量异常："+count);
                    for(long n=0;n<count;n++) skipEntity(in);
                    if(haveFrame) elapsed+=Math.max(0.0,frameTime);
                    haveFrame=true; out.frames.add(new Frame(index,serverTime,frameTime,elapsed,currentMap,chunkOffset,(int)count));
                } else if("MAP ".equals(chunk)) {
                    currentMap=readString(in); out.mapChanges++;
                } else if("END!".equals(chunk)) {
                    long declared=u64(in);
                    out.cleanEnd=declared==out.frames.size() && in.read()==-1;
                    break;
                } else throw new IOException("未知 GMR 数据块："+chunk);
                } catch (EOFException truncatedChunk) {
                    // Keep all previously completed frames if the final chunk was interrupted.
                    break;
                }
            }
            return out;
        }
        private static final class CountingInputStream extends java.io.FilterInputStream {
            long count;
            CountingInputStream(InputStream in) { super(in); }
            @Override public int read() throws IOException {
                int value=super.read(); if(value>=0) count++; return value;
            }
            @Override public int read(byte[] b,int off,int len) throws IOException {
                int n=super.read(b,off,len); if(n>0) count+=n; return n;
            }
            @Override public long skip(long n) throws IOException {
                long skipped=super.skip(n); count+=skipped; return skipped;
            }
        }
        private static void skipEntity(DataInputStream in) throws IOException {
            u32(in); u32(in);
            for(int i=0;i<14;i++) readString(in);
            for(int n:ENTITY_FIXED_BYTES) skipExact(in,n);
        }
        private static String readString(DataInputStream in) throws IOException {
            return new String(readExact(in,u16(in)),StandardCharsets.UTF_8);
        }
        private static int u16(DataInputStream in) throws IOException {
            int a=in.readUnsignedByte(),b=in.readUnsignedByte(); return a|(b<<8);
        }
        private static long u32(DataInputStream in) throws IOException {
            long a=in.readUnsignedByte(),b=in.readUnsignedByte(),c=in.readUnsignedByte(),d=in.readUnsignedByte();
            return a|(b<<8)|(c<<16)|(d<<24);
        }
        private static long u64(DataInputStream in) throws IOException {
            long lo=u32(in),hi=u32(in); return lo|(hi<<32);
        }
        private static float f32(DataInputStream in) throws IOException { return Float.intBitsToFloat((int)u32(in)); }
        private static byte[] readExact(DataInputStream in,int n) throws IOException {
            byte[] b=new byte[n]; in.readFully(b); return b;
        }
        private static void skipExact(DataInputStream in,long n) throws IOException {
            while(n>0) { long k=in.skip(n); if(k<=0) { if(in.read()<0) throw new EOFException("GMR 数据不完整"); k=1; } n-=k; }
        }
    }
}