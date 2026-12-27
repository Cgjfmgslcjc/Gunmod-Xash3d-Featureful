#!/usr/bin/env python3
"""Replace Featureful's minimal launcher with the Chinese Gunmod Android launcher."""
from pathlib import Path
import argparse
import sys

ROOT = Path(__file__).resolve().parents[1]
BASE = ROOT / "upstream" / "halflife-featureful" / "android" / "app" / "src" / "main"
FILES = {
    BASE / "res/values/ic_launcher_background.xml": "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<resources>\n    <color name=\"ic_launcher_background\">#050505</color>\n</resources>\n",
    BASE / "res/mipmap-anydpi-v26/ic_launcher_foreground.xml": "<vector xmlns:android=\"http://schemas.android.com/apk/res/android\" android:height=\"108dp\" android:viewportHeight=\"1024\" android:viewportWidth=\"1024\" android:width=\"108dp\">\n    <path android:fillColor=\"#FFFFFFFF\" android:pathData=\"M352.3,335.9l0,64.8l45.7,0l69.9,113l-109.9,171.8l87.3,0l68.4,-103.5l65.5,103.5l90,0l0,-62l-42,-0.7l-70.4,-112.1l109.3,-174.8l-84.1,0l-68.3,106.4l-69,-106.4z\"/>\n</vector>\n",
    BASE / "java/su/xash/featureful/MainActivity.java": r"""package su.xash.featureful;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.AlertDialog;
import android.app.Dialog;
import android.content.ComponentName;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Bundle;
import android.text.Html;
import android.text.method.LinkMovementMethod;
import android.view.Gravity;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

public class MainActivity extends Activity {
    private static final String PREF_NAME = "gunmod_launcher";
    private static final String KEY_ARGV = "launch_args";
    private static final String ENGINE_PACKAGE = "su.xash.engine";
    private static final String TEST_ENGINE_PACKAGE = "su.xash.engine.test";
    private static final String DEFAULT_ARGS = "-console -log -maxplayers 4 +deathmatch 1 +mp_friendlyfire 0";
    private SharedPreferences prefs;
    private TextView engineStatus;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setTaskDescription(new ActivityManager.TaskDescription(
            getString(R.string.app_name), (android.graphics.Bitmap) null, getColor(R.color.ic_launcher_background)));
        if (getActionBar() != null) getActionBar().hide();
        getWindow().getDecorView().setSystemUiVisibility(0);
        getWindow().setStatusBarColor(getColor(R.color.ic_launcher_background));
        getWindow().setNavigationBarColor(getColor(R.color.ic_launcher_background));
        setContentView(R.layout.activity_main);
        prefs = getSharedPreferences(PREF_NAME, MODE_PRIVATE);
        engineStatus = findViewById(R.id.engine_status);
        updateEngineStatus();

        String savedArgs = prefs.getString(KEY_ARGV, DEFAULT_ARGS);
        String cleanArgs = sanitizeArguments(savedArgs);
        if (!cleanArgs.equals(savedArgs))
            prefs.edit().putString(KEY_ARGV, cleanArgs).apply();

        findViewById(R.id.button_launch).setOnClickListener(v ->
            startGame(sanitizeArguments(prefs.getString(KEY_ARGV, DEFAULT_ARGS))));
        findViewById(R.id.button_arguments).setOnClickListener(v -> showArgumentsDialog());
        findViewById(R.id.button_features).setOnClickListener(v -> showFeatureGuide());
        findViewById(R.id.button_project).setOnClickListener(v ->
            startActivity(new Intent(Intent.ACTION_VIEW,
                Uri.parse("https://github.com/Cgjfmgslcjc/Gunmod-Xash3d-Featureful"))));
        findViewById(R.id.button_bilibili).setOnClickListener(v ->
            startActivity(new Intent(Intent.ACTION_VIEW,
                Uri.parse("https://bili2233.cn/vTLOGCi"))));
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (engineStatus != null) updateEngineStatus();
    }

    private boolean isEngineInstalled() {
        try {
            getPackageManager().getPackageInfo(TEST_ENGINE_PACKAGE, 0);
            return true;
        } catch (PackageManager.NameNotFoundException ignored) {
            try {
                getPackageManager().getPackageInfo(ENGINE_PACKAGE, 0);
                return true;
            } catch (PackageManager.NameNotFoundException ignoredAgain) {
                return false;
            }
        }
    }

    private void updateEngineStatus() {
        if (engineStatus == null) return;
        boolean installed = isEngineInstalled();
        engineStatus.setText(installed
            ? getString(R.string.engine_status_ready)
            : getString(R.string.engine_status_missing));
        engineStatus.setTextColor(installed ? Color.rgb(116, 220, 157) : Color.rgb(189, 189, 189));
    }

    private String sanitizeArguments(String argv) {
        String[] parts = argv.trim().split("\\s+");
        StringBuilder clean = new StringBuilder();
        boolean hasMaxPlayers = false;
        for (int i = 0; i < parts.length; ++i) {
            if (parts[i].equals("-maxplayers") || parts[i].equals("+maxplayers")) {
                hasMaxPlayers = true;
            }
            if (parts[i].equals("+coop") && i + 1 < parts.length && parts[i + 1].equals("1")) {
                ++i;
                continue;
            }
            if (parts[i].isEmpty()) continue;
            if (clean.length() > 0) clean.append(' ');
            clean.append(parts[i]);
        }
        // FakeClient-based single-player companions need at least one client
        // slot in addition to the local player. Respect an explicit override.
        if (!hasMaxPlayers) {
            if (clean.length() > 0) clean.append(' ');
            clean.append("-maxplayers 4");
        }
        return clean.toString();
    }

    private void showArgumentsDialog() {
        EditText input = new EditText(this);
        input.setSingleLine(true);
        input.setText(sanitizeArguments(prefs.getString(KEY_ARGV, DEFAULT_ARGS)));
        input.setSelection(input.getText().length());
        int pad = dp(20);
        input.setPadding(pad, pad, pad, pad);
        new AlertDialog.Builder(this)
            .setTitle(R.string.arguments_title)
            .setMessage(R.string.arguments_message)
            .setView(input)
            .setNegativeButton(R.string.cancel, null)
            .setPositiveButton(R.string.save, (dialog, which) ->
                prefs.edit().putString(KEY_ARGV, input.getText().toString()).apply())
            .show();
    }

    private int dp(float value) {
        return (int) (value * getResources().getDisplayMetrics().density + 0.5f);
    }

    private GradientDrawable roundedBackground(int color, int radiusDp) {
        GradientDrawable shape = new GradientDrawable();
        shape.setColor(color);
        shape.setCornerRadius(dp(radiusDp));
        return shape;
    }

    private TextView label(String text, float size, int color, boolean bold) {
        TextView view = new TextView(this);
        view.setText(text);
        view.setTextSize(size);
        view.setTextColor(color);
        if (bold) view.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        return view;
    }

    private void showFeatureGuide() {
        Dialog dialog = new Dialog(this);
        dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);

        LinearLayout panel = new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setBackground(roundedBackground(Color.rgb(16, 18, 22), 18));
        panel.setClipToOutline(true);

        LinearLayout header = new LinearLayout(this);
        header.setGravity(Gravity.CENTER_VERTICAL);
        header.setPadding(dp(20), dp(17), dp(14), dp(15));
        header.setBackgroundColor(Color.rgb(23, 26, 31));
        header.setOrientation(LinearLayout.HORIZONTAL);

        LinearLayout heading = new LinearLayout(this);
        heading.setOrientation(LinearLayout.VERTICAL);
        TextView title = label("GUNMOD / 功能介绍", 19, Color.WHITE, true);
        TextView subtitle = label("FEATURES  ·  使用说明", 10, Color.rgb(143, 153, 166), true);
        subtitle.setLetterSpacing(0.08f);
        heading.addView(title);
        LinearLayout.LayoutParams subParams = new LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        subParams.topMargin = dp(4);
        heading.addView(subtitle, subParams);
        header.addView(heading, new LinearLayout.LayoutParams(0, -2, 1));

        TextView close = label("×", 29, Color.rgb(190, 197, 207), false);
        close.setGravity(Gravity.CENTER);
        close.setBackground(roundedBackground(Color.rgb(39, 43, 50), 12));
        header.addView(close, new LinearLayout.LayoutParams(dp(42), dp(42)));
        close.setOnClickListener(v -> dialog.dismiss());
        panel.addView(header);

        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(false);
        scroll.setVerticalScrollBarEnabled(true);
        LinearLayout markdown = new LinearLayout(this);
        markdown.setOrientation(LinearLayout.VERTICAL);
        markdown.setPadding(dp(20), dp(18), dp(20), dp(24));
        renderMarkdown(loadFeatureGuide(), markdown);
        scroll.addView(markdown);
        panel.addView(scroll, new LinearLayout.LayoutParams(-1, 0, 1));

        View divider = new View(this);
        divider.setBackgroundColor(Color.rgb(42, 46, 53));
        panel.addView(divider, new LinearLayout.LayoutParams(-1, dp(1)));

        LinearLayout footer = new LinearLayout(this);
        footer.setGravity(Gravity.CENTER_VERTICAL);
        footer.setPadding(dp(18), dp(10), dp(16), dp(10));
        TextView footerText = label("GUNMOD  ·  ANDROID ARM64", 10, Color.rgb(125, 134, 146), true);
        footer.addView(footerText, new LinearLayout.LayoutParams(0, -2, 1));
        Button done = new Button(this);
        done.setText("关闭");
        done.setTextColor(Color.WHITE);
        done.setBackgroundTintList(android.content.res.ColorStateList.valueOf(Color.rgb(48, 55, 65)));
        footer.addView(done, new LinearLayout.LayoutParams(dp(88), dp(44)));
        done.setOnClickListener(v -> dialog.dismiss());
        panel.addView(footer);

        dialog.setContentView(panel);
        Window window = dialog.getWindow();
        if (window != null) {
            window.setBackgroundDrawableResource(android.R.color.transparent);
            window.addFlags(WindowManager.LayoutParams.FLAG_DIM_BEHIND);
            WindowManager.LayoutParams params = window.getAttributes();
            params.width = (int) (getResources().getDisplayMetrics().widthPixels * 0.94f);
            params.height = (int) (getResources().getDisplayMetrics().heightPixels * 0.84f);
            params.dimAmount = 0.72f;
            window.setAttributes(params);
        }
        dialog.show();
        if (window != null) {
            window.setLayout(
                (int) (getResources().getDisplayMetrics().widthPixels * 0.94f),
                (int) (getResources().getDisplayMetrics().heightPixels * 0.84f));
        }
    }

    private String loadFeatureGuide() {
        try (InputStream input = getResources().openRawResource(R.raw.feature_guide);
             ByteArrayOutputStream output = new ByteArrayOutputStream()) {
            byte[] buffer = new byte[4096];
            int count;
            while ((count = input.read(buffer)) != -1) output.write(buffer, 0, count);
            return output.toString("UTF-8");
        } catch (Exception error) {
            return "# 功能说明暂不可用\n\n无法读取内置功能说明文件。";
        }
    }

    private String escapeHtml(String value) {
        return value.replace("&", "&amp;").replace("<", "&lt;")
            .replace(">", "&gt;").replace("\"", "&quot;");
    }

    private String inlineMarkdown(String source) {
        String html = escapeHtml(source);
        Pattern link = Pattern.compile("\\[([^\\]]+)\\]\\((https?://[^ )]+)\\)");
        Matcher links = link.matcher(html);
        StringBuffer linked = new StringBuffer();
        while (links.find()) {
            String replacement = "<a href=\"" + links.group(2) + "\">" + links.group(1) + "</a>";
            links.appendReplacement(linked, Matcher.quoteReplacement(replacement));
        }
        links.appendTail(linked);
        html = linked.toString();
        html = html.replaceAll("\\*\\*(.+?)\\*\\*", "<b>$1</b>");
        html = html.replaceAll("(?<!\\*)\\*([^*]+)\\*(?!\\*)", "<i>$1</i>");
        html = html.replaceAll("`([^`]+)`", "<tt>$1</tt>");
        return html;
    }

    private TextView markdownText(String html, float size, int color, boolean bold) {
        TextView text = new TextView(this);
        text.setText(Html.fromHtml(html, Html.FROM_HTML_MODE_LEGACY));
        text.setTextSize(size);
        text.setTextColor(color);
        text.setLineSpacing(dp(3), 1.0f);
        if (bold) text.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        text.setLinkTextColor(Color.rgb(111, 174, 255));
        text.setMovementMethod(LinkMovementMethod.getInstance());
        text.setHighlightColor(Color.TRANSPARENT);
        return text;
    }

    private void renderMarkdown(String source, LinearLayout target) {
        String[] lines = source.replace("\r", "").split("\n");
        StringBuilder paragraph = new StringBuilder();
        boolean inCode = false;
        StringBuilder code = new StringBuilder();

        for (String raw : lines) {
            String line = raw.trim();
            if (line.startsWith("```")) {
                flushParagraph(paragraph, target);
                if (inCode) {
                    TextView block = label(code.toString(), 12, Color.rgb(205, 215, 226), false);
                    block.setTypeface(Typeface.MONOSPACE);
                    block.setPadding(dp(13), dp(11), dp(13), dp(11));
                    block.setBackground(roundedBackground(Color.rgb(29, 33, 40), 9));
                    addBlock(target, block, 10);
                    code.setLength(0);
                    inCode = false;
                } else {
                    inCode = true;
                }
                continue;
            }
            if (inCode) {
                if (code.length() > 0) code.append('\n');
                code.append(raw);
                continue;
            }
            if (line.isEmpty()) {
                flushParagraph(paragraph, target);
                continue;
            }
            if (line.matches("^[-*_]{3,}$")) {
                flushParagraph(paragraph, target);
                View rule = new View(this);
                rule.setBackgroundColor(Color.rgb(48, 53, 62));
                addBlock(target, rule, 14);
                rule.getLayoutParams().height = dp(1);
                continue;
            }
            if (line.startsWith("#")) {
                flushParagraph(paragraph, target);
                int level = 0;
                while (level < line.length() && line.charAt(level) == '#') level++;
                String heading = line.substring(level).trim();
                float size = level == 1 ? 23 : level == 2 ? 19 : 16;
                TextView view = markdownText(inlineMarkdown(heading), size, Color.rgb(244, 247, 251), true);
                addBlock(target, view, level == 1 ? 18 : 14);
                continue;
            }
            if (line.startsWith(">")) {
                flushParagraph(paragraph, target);
                TextView quote = markdownText(inlineMarkdown(line.substring(1).trim()), 13,
                    Color.rgb(174, 185, 199), false);
                quote.setPadding(dp(13), dp(9), dp(11), dp(9));
                quote.setBackground(roundedBackground(Color.rgb(27, 32, 39), 7));
                addBlock(target, quote, 10);
                continue;
            }
            if (line.matches("^[-+]\\s+.*") || line.matches("^\\d+\\.\\s+.*")) {
                flushParagraph(paragraph, target);
                String item = line.replaceFirst("^[-+]\\s+", "•  ").replaceFirst("^(\\d+\\.)\\s+", "$1  ");
                TextView bullet = markdownText(inlineMarkdown(item), 14, Color.rgb(214, 220, 229), false);
                bullet.setPadding(dp(4), dp(2), dp(2), dp(2));
                addBlock(target, bullet, 5);
                continue;
            }
            if (paragraph.length() > 0) paragraph.append("<br>");
            paragraph.append(inlineMarkdown(line));
        }
        if (inCode) {
            TextView block = label(code.toString(), 12, Color.rgb(205, 215, 226), false);
            block.setTypeface(Typeface.MONOSPACE);
            block.setPadding(dp(13), dp(11), dp(13), dp(11));
            block.setBackground(roundedBackground(Color.rgb(29, 33, 40), 9));
            addBlock(target, block, 10);
        }
        flushParagraph(paragraph, target);
    }

    private void flushParagraph(StringBuilder paragraph, LinearLayout target) {
        if (paragraph.length() == 0) return;
        TextView body = markdownText(paragraph.toString(), 14, Color.rgb(205, 212, 222), false);
        addBlock(target, body, 11);
        paragraph.setLength(0);
    }

    private void addBlock(LinearLayout parent, View child, int bottomDp) {
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(-1, -2);
        params.bottomMargin = dp(bottomDp);
        parent.addView(child, params);
    }

    private void startGame(String argv) {
        String pkg = TEST_ENGINE_PACKAGE;
        try {
            getPackageManager().getPackageInfo(pkg, 0);
        } catch (PackageManager.NameNotFoundException e) {
            pkg = ENGINE_PACKAGE;
            try {
                getPackageManager().getPackageInfo(pkg, 0);
            } catch (PackageManager.NameNotFoundException ex) {
                new AlertDialog.Builder(this)
                    .setTitle(R.string.engine_not_found_title)
                    .setMessage(R.string.engine_not_found_msg)
                    .setPositiveButton(R.string.download, (dialog, which) ->
                        startActivity(new Intent(Intent.ACTION_VIEW,
                            Uri.parse("https://github.com/FWGS/xash3d-fwgs/releases/tag/continuous"))))
                    .setNegativeButton(R.string.cancel, null)
                    .show();
                return;
            }
        }

        Intent intent = new Intent();
        intent.setComponent(new ComponentName(pkg, "su.xash.engine.XashActivity"));
        intent.putExtra("gamedir", "valve");
        intent.putExtra("gamelibdir", getApplicationInfo().nativeLibraryDir);
        intent.putExtra("argv", argv);
        intent.putExtra("package", getPackageName());
        intent.setFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        startActivity(intent);
    }
}""",
    BASE / "res/layout/activity_main.xml": "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<ScrollView xmlns:android=\"http://schemas.android.com/apk/res/android\"\n    android:layout_width=\"match_parent\"\n    android:layout_height=\"match_parent\"\n    android:background=\"@color/ic_launcher_background\"\n    android:fillViewport=\"true\">\n\n    <LinearLayout\n        android:id=\"@+id/layout_launcher\"\n        android:layout_width=\"match_parent\"\n        android:layout_height=\"wrap_content\"\n        android:orientation=\"vertical\"\n        android:padding=\"24dp\">\n\n        <TextView\n            android:layout_width=\"wrap_content\"\n            android:layout_height=\"wrap_content\"\n            android:layout_marginTop=\"24dp\"\n            android:letterSpacing=\"0.18\"\n            android:text=\"XASH3D  /  FWGS 0.21\"\n            android:textColor=\"#999999\"\n            android:textSize=\"12sp\"\n            android:textStyle=\"bold\" />\n\n        <TextView\n            android:layout_width=\"match_parent\"\n            android:layout_height=\"wrap_content\"\n            android:layout_marginTop=\"18dp\"\n            android:text=\"GUNMOD\"\n            android:textColor=\"#F2F5F8\"\n            android:textSize=\"42sp\"\n            android:textStyle=\"bold\" />\n\n        <TextView\n            android:layout_width=\"match_parent\"\n            android:layout_height=\"wrap_content\"\n            android:layout_marginTop=\"4dp\"\n            android:text=\"重返战场。\"\n            android:textColor=\"#BDBDBD\"\n            android:textSize=\"20sp\"\n            android:textStyle=\"bold\" />\n\n        <TextView\n            android:layout_width=\"match_parent\"\n            android:layout_height=\"wrap_content\"\n            android:layout_marginTop=\"12dp\"\n            android:lineSpacingExtra=\"4dp\"\n            android:text=\"基于 Xash3D FWGS 0.21 与 Half-Life Featureful 的 Gunmod 移植版本。\"\n            android:textColor=\"#C4C4C4\"\n            android:textSize=\"14sp\" />\n\n        <LinearLayout\n            android:layout_width=\"match_parent\"\n            android:layout_height=\"wrap_content\"\n            android:layout_marginTop=\"28dp\"\n            android:background=\"#141414\"\n            android:orientation=\"vertical\"\n            android:padding=\"18dp\">\n\n            <TextView\n                android:layout_width=\"wrap_content\"\n                android:layout_height=\"wrap_content\"\n                android:text=\"运行环境\"\n                android:textColor=\"#E8EDF3\"\n                android:textSize=\"15sp\"\n                android:textStyle=\"bold\" />\n\n            <TextView\n                android:id=\"@+id/engine_status\"\n                android:layout_width=\"match_parent\"\n                android:layout_height=\"wrap_content\"\n                android:layout_marginTop=\"9dp\"\n                android:text=\"正在检查 Xash3D 引擎…\"\n                android:textColor=\"#BDBDBD\"\n                android:textSize=\"14sp\" />\n\n            <TextView\n                android:layout_width=\"match_parent\"\n                android:layout_height=\"wrap_content\"\n                android:layout_marginTop=\"8dp\"\n                android:text=\"需要单独安装兼容的 Xash3D FWGS 0.21 引擎。\"\n                android:textColor=\"#999999\"\n                android:textSize=\"12sp\" />\n        </LinearLayout>\n\n        <Button\n            android:id=\"@+id/button_launch\"\n            android:layout_width=\"match_parent\"\n            android:layout_height=\"58dp\"\n            android:layout_marginTop=\"28dp\"\n            android:backgroundTint=\"#242424\"\n            android:text=\"启动游戏\"\n            android:textColor=\"#FFFFFF\"\n            android:textSize=\"17sp\"\n            android:textStyle=\"bold\" />\n\n        <Button\n            android:id=\"@+id/button_arguments\"\n            android:layout_width=\"match_parent\"\n            android:layout_height=\"52dp\"\n            android:layout_marginTop=\"10dp\"\n            android:backgroundTint=\"#1B1B1B\"\n            android:text=\"启动参数\"\n            android:textColor=\"#E8EDF3\"\n            android:textSize=\"14sp\" />\n\n        <Button\n            android:id=\"@+id/button_features\"\n            android:layout_width=\"match_parent\"\n            android:layout_height=\"52dp\"\n            android:layout_marginTop=\"10dp\"\n            android:backgroundTint=\"#1B1B1B\"\n            android:text=\"功能介绍 / 使用说明\"\n            android:textColor=\"#E8EDF3\"\n            android:textSize=\"14sp\" />\n\n        <Button\n            android:id=\"@+id/button_project\"\n            android:layout_width=\"match_parent\"\n            android:layout_height=\"52dp\"\n            android:layout_marginTop=\"10dp\"\n            android:backgroundTint=\"#1B1B1B\"\n            android:text=\"项目主页 / 更新信息\"\n            android:textColor=\"#E8EDF3\"\n            android:textSize=\"14sp\" />\n\n        <Button\n            android:id=\"@+id/button_bilibili\"\n            android:layout_width=\"match_parent\"\n            android:layout_height=\"52dp\"\n            android:layout_marginTop=\"10dp\"\n            android:backgroundTint=\"#1B1B1B\"\n            android:text=\"哔哩哔哩主页 · 小古攵\"\n            android:textColor=\"#FB7299\"\n            android:textSize=\"14sp\" />\n\n        <TextView\n            android:layout_width=\"match_parent\"\n            android:layout_height=\"wrap_content\"\n            android:layout_marginTop=\"30dp\"\n            android:gravity=\"center\"\n            android:text=\"GUNMOD · ANDROID ARM64\"\n            android:textColor=\"#777777\"\n            android:textSize=\"10sp\" />\n\n        <TextView\n            android:layout_width=\"match_parent\"\n            android:layout_height=\"wrap_content\"\n            android:layout_marginTop=\"12dp\"\n            android:gravity=\"center\"\n            android:text=\"由小古攵和GPT创作\"\n            android:textColor=\"#999999\"\n            android:textSize=\"12sp\" />\n    </LinearLayout>\n</ScrollView>\n",
    BASE / "res/values/strings.xml": "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<resources>\n    <string name=\"app_name\">Gunmod</string>\n    <string name=\"launch_button\">启动游戏</string>\n    <string name=\"cmd_args_text\">启动参数</string>\n    <string name=\"engine_not_found_title\">未找到 Xash3D 引擎</string>\n    <string name=\"engine_not_found_msg\">设备上没有安装 Xash3D FWGS。是否前往 GitHub 下载兼容版本？</string>\n    <string name=\"engine_status_ready\">● 已检测到 Xash3D 引擎</string>\n    <string name=\"engine_status_missing\">● 未检测到 Xash3D 引擎</string>\n    <string name=\"arguments_title\">启动参数</string>\n    <string name=\"arguments_message\">修改传递给 Xash3D 的命令行参数。</string>\n    <string name=\"cancel\">取消</string>\n    <string name=\"save\">保存</string>\n    <string name=\"download\">前往下载</string>\n    <string name=\"ok\">确定</string>\n    <string name=\"feature_guide_title\">Gunmod 功能与使用说明</string>\n    <string name=\"feature_guide_content\">【新增武器】\n\n重力枪（weapon_gravgun）：主攻击抓取或释放目标，副攻击推动目标。可与部分物理实体、AR2 能量球及巴比伦之门 Bolt 交互。不同实体的支持程度可能不同。\n\nAR2（weapon_ar2）：主攻击与副攻击使用不同攻击模式；副攻击发射能量球。能量球具有碰撞、伤害和爆炸效果，也可与重力枪交互。\n\nBig Cock（weapon_big_cock）：Gunmod 扩展武器，使用其配置的武器参数、弹药和攻击事件。\n\n巴比伦之门（weapon_gateofbabylon）：主攻击发射已准备的门/投射物，副攻击生成额外传送门；最多七个。达到上限后继续使用副攻击会清除现有传送门。投射物可造成伤害，部分情况下可被重力枪抓取。\n\n传送枪（weapon_portalgun）：主、副攻击分别发射两种颜色的传送门；再次发射同一颜色会替换旧门。两个门连接后，玩家进入其中一个即可从另一个离开，并尝试保留移动动量。不同墙面、地面和天花板组合仍在持续测试。\n\n飞行撬棍：持有普通撬棍时使用副攻击投掷；命中目标造成伤害，随后会尝试重新生成可拾取撬棍。\n\n【移动装备】\n\nJump Kit（item_jumpkit）：拾取后获得二段跳、滑铲、贴墙和墙跑能力。空中松开跳跃键后再次按下可触发二段跳；达到速度条件后蹲下可滑铲；靠近墙面可吸附并沿墙移动，离墙后有短暂重新吸附限制。具体手感与数值仍在调整。\n\n【实体与物理】\n\nprop：Gunmod 物理道具实体，支持自定义物理属性、碰撞及部分破坏行为，可与重力枪交互。\n\nbottle：瓶子实体，具有独立的物理和交互逻辑。\n\ngm_grenade：Gunmod 定时手榴弹，具有弹跳、定时爆炸和范围伤害。\n\n【合作模式】\n\nCo-op 拾取共享：武器、物品和弹药可分发给存活队友。共享武器会在部分重生和地图切换流程中恢复；消耗品与弹药不保证完整恢复。\n\n检查点指令：mp_coop_checkpoints 1/0 开关检查点；coop_checkpoint 建立检查点；coop_checkpoint_list 查看列表；coop_loadcheckpoint &lt;index&gt; 载入指定检查点。\n\nmp_semclip：控制合作模式半穿透碰撞。mp_coop_noangry：抑制玩家伤害引起的友好 Talk Monster 仇恨反应。\n\n【HUD】\n\nhud_colorful 1：启用 HUD 彩虹色循环；hud_colorful 0：关闭并恢复原配色。此功能需要包含对应客户端 HUD 修改的版本。\n\n【武器扩展】\n\nweapon_pistol3、weapon_smg3、weapon_rifle3、weapon_shotgun3、weapon_sniperrifle3 是可配置武器占位符，不代表已经配置好完整武器。实际可用性取决于武器配置及启用设置。\n\n【注意】\n\n游戏内武器操作沿用主攻击/副攻击按键；实际按键以玩家目前的控制设置为准。部分功能仍在移植或测试中，尤其是传送枪视角与动量、多人同步、检查点存读档，以及部分实体交互。此列表介绍的是扩展功能，不代表每项都已通过设备实测。</string>\n</resources>\n",
    BASE / "res/values/styles.xml": "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<resources>\n    <style name=\"AppTheme\" parent=\"@android:style/Theme.Material\">\n        <item name=\"android:actionBarStyle\">@style/MyActionBar</item>\n        <item name=\"android:colorPrimary\">@color/ic_launcher_background</item>\n        <item name=\"android:colorPrimaryDark\">@color/ic_launcher_background</item>\n        <item name=\"android:colorAccent\">@color/ic_launcher_background</item>\n        <item name=\"android:statusBarColor\">@color/ic_launcher_background</item>\n        <item name=\"android:navigationBarColor\">@color/ic_launcher_background</item>\n        <item name=\"android:windowBackground\">@color/ic_launcher_background</item>\n        <item name=\"android:windowLightStatusBar\">false</item>\n        <item name=\"android:windowLightNavigationBar\">false</item>\n    </style>\n    <style name=\"MyActionBar\" parent=\"@android:style/Widget.Material.ActionBar\">\n        <item name=\"android:background\">@color/ic_launcher_background</item>\n        <item name=\"android:titleTextStyle\">@style/MyActionBarTitleText</item>\n    </style>\n    <style name=\"MyActionBarTitleText\" parent=\"@android:style/TextAppearance.Material.Widget.ActionBar.Title\">\n        <item name=\"android:textColor\">#FFFFFF</item>\n    </style>\n</resources>\n",
}


# Keep the Markdown guide as the single source of truth for the launcher dialog.
FILES[BASE / "res/raw/feature_guide.md"] = (ROOT / "docs" / "GUNMOD_FEATURE_GUIDE.md").read_text(encoding="utf-8")

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    for path in FILES:
        path.parent.mkdir(parents=True, exist_ok=True)
    missing = [str(path) for path in FILES if not path.parent.is_dir()]
    if missing:
        raise SystemExit("Featureful launcher source tree missing: " + ", ".join(missing))
    errors = []
    for path, expected in FILES.items():
        current = path.read_text(encoding="utf-8") if path.exists() else None
        if args.check:
            if current != expected:
                errors.append(str(path.relative_to(ROOT)))
        elif current != expected:
            path.write_text(expected, encoding="utf-8")
    manifest = BASE / "AndroidManifest.xml"
    manifest_text = manifest.read_text(encoding="utf-8")
    if 'android:label="@string/app_name"' not in manifest_text:
        if manifest_text.count('android:label="Featureful"') != 1:
            errors.append("AndroidManifest.xml: expected one Featureful app label")
        elif not args.check:
            manifest.write_text(manifest_text.replace('android:label="Featureful"', 'android:label="@string/app_name"', 1), encoding="utf-8")
        else:
            errors.append("AndroidManifest.xml")
    if errors:
        raise SystemExit("Launcher patch mismatch: " + ", ".join(errors))
    print("OK: " + ("validated" if args.check else "installed") + " Chinese Gunmod launcher UI")
    return 0

if __name__ == "__main__":
    sys.exit(main())
