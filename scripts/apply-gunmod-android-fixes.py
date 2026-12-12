#!/usr/bin/env python3
"""Fix cross-app Xash3D launch paths and assign Gunmod its own Android package ID."""
from pathlib import Path
import argparse
import sys

ROOT = Path(__file__).resolve().parents[1]
BASE = ROOT / "upstream" / "halflife-featureful" / "android" / "app"
JAVA = BASE / "src/main/java/su/xash/featureful/MainActivity.java"
GRADLE = BASE / "build.gradle"
MANIFEST = BASE / "src/main/AndroidManifest.xml"
EXPECTED_JAVA = "package su.xash.featureful;\n\nimport android.Manifest;\nimport android.app.Activity;\nimport android.app.AlertDialog;\nimport android.content.ComponentName;\nimport android.content.Intent;\nimport android.content.SharedPreferences;\nimport android.content.pm.PackageManager;\nimport android.graphics.Color;\nimport android.net.Uri;\nimport android.os.Build;\nimport android.os.Bundle;\nimport android.os.Environment;\nimport android.provider.Settings;\nimport android.widget.EditText;\nimport android.widget.TextView;\n\npublic class MainActivity extends Activity {\n    private static final String PREF_NAME = \"gunmod_launcher\";\n    private static final String KEY_ARGV = \"launch_args\";\n    private static final String ENGINE_PACKAGE = \"su.xash.engine\";\n    private static final String TEST_ENGINE_PACKAGE = \"su.xash.engine.test\";\n    private static final int REQUEST_STORAGE_PERMISSION = 714;\n    private static final int REQUEST_STORAGE_SETTINGS = 715;\n    private SharedPreferences prefs;\n    private TextView engineStatus;\n    private String pendingLaunchArgs;\n\n    @Override\n    protected void onCreate(Bundle savedInstanceState) {\n        super.onCreate(savedInstanceState);\n        if (getActionBar() != null) getActionBar().hide();\n        getWindow().getDecorView().setSystemUiVisibility(0);\n        getWindow().setStatusBarColor(Color.rgb(12, 17, 24));\n        getWindow().setNavigationBarColor(Color.rgb(12, 17, 24));\n        setContentView(R.layout.activity_main);\n        prefs = getSharedPreferences(PREF_NAME, MODE_PRIVATE);\n        engineStatus = findViewById(R.id.engine_status);\n        updateEngineStatus();\n\n        findViewById(R.id.button_launch).setOnClickListener(v ->\n            startGame(prefs.getString(KEY_ARGV, \"-console -log +deathmatch 1 +coop 1 +mp_friendlyfire 0\").trim()));\n        findViewById(R.id.button_arguments).setOnClickListener(v -> showArgumentsDialog());\n        findViewById(R.id.button_project).setOnClickListener(v ->\n            startActivity(new Intent(Intent.ACTION_VIEW,\n                Uri.parse(\"https://github.com/Cgjfmgslcjc/Gunmod-Xash3d-Featureful\"))));\n    }\n\n    @Override\n    protected void onResume() {\n        super.onResume();\n        if (engineStatus != null) updateEngineStatus();\n        if (pendingLaunchArgs != null && Build.VERSION.SDK_INT >= 30\n                && Environment.isExternalStorageManager()) {\n            String args = pendingLaunchArgs;\n            pendingLaunchArgs = null;\n            launchGameNow(args);\n        }\n    }\n\n    private boolean isEngineInstalled() {\n        try {\n            getPackageManager().getPackageInfo(TEST_ENGINE_PACKAGE, 0);\n            return true;\n        } catch (PackageManager.NameNotFoundException ignored) {\n            try {\n                getPackageManager().getPackageInfo(ENGINE_PACKAGE, 0);\n                return true;\n            } catch (PackageManager.NameNotFoundException ignoredAgain) {\n                return false;\n            }\n        }\n    }\n\n    private void updateEngineStatus() {\n        if (engineStatus == null) return;\n        boolean installed = isEngineInstalled();\n        engineStatus.setText(installed\n            ? getString(R.string.engine_status_ready)\n            : getString(R.string.engine_status_missing));\n        engineStatus.setTextColor(installed ? Color.rgb(116, 220, 157) : Color.rgb(255, 184, 92));\n    }\n\n    private void showArgumentsDialog() {\n        EditText input = new EditText(this);\n        input.setSingleLine(true);\n        input.setText(prefs.getString(KEY_ARGV, \"-console -log +deathmatch 1 +coop 1 +mp_friendlyfire 0\"));\n        input.setSelection(input.getText().length());\n        int pad = (int) (20 * getResources().getDisplayMetrics().density);\n        input.setPadding(pad, pad, pad, pad);\n        new AlertDialog.Builder(this)\n            .setTitle(R.string.arguments_title)\n            .setMessage(R.string.arguments_message)\n            .setView(input)\n            .setNegativeButton(R.string.cancel, null)\n            .setPositiveButton(R.string.save, (dialog, which) ->\n                prefs.edit().putString(KEY_ARGV, input.getText().toString()).apply())\n            .show();\n    }\n\n    private boolean hasSharedStorageAccess() {\n        if (Build.VERSION.SDK_INT >= 30) return Environment.isExternalStorageManager();\n        if (Build.VERSION.SDK_INT >= 23) {\n            return checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE)\n                    == PackageManager.PERMISSION_GRANTED;\n        }\n        return true;\n    }\n\n    private void startGame(String argv) {\n        if (Build.VERSION.SDK_INT >= 30 && !Environment.isExternalStorageManager()) {\n            pendingLaunchArgs = argv;\n            try {\n                Intent settings = new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION);\n                settings.setData(Uri.parse(\"package:\" + getPackageName()));\n                startActivityForResult(settings, REQUEST_STORAGE_SETTINGS);\n            } catch (Exception e) {\n                pendingLaunchArgs = null;\n                showStorageError(e.getMessage());\n            }\n            return;\n        }\n        if (Build.VERSION.SDK_INT >= 23\n                && checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE)\n                    != PackageManager.PERMISSION_GRANTED) {\n            pendingLaunchArgs = argv;\n            requestPermissions(new String[]{Manifest.permission.WRITE_EXTERNAL_STORAGE},\n                    REQUEST_STORAGE_PERMISSION);\n            return;\n        }\n        launchGameNow(argv);\n    }\n\n    @Override\n    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] grantResults) {\n        super.onRequestPermissionsResult(requestCode, permissions, grantResults);\n        if (requestCode != REQUEST_STORAGE_PERMISSION) return;\n        if (grantResults.length > 0 && grantResults[0] == PackageManager.PERMISSION_GRANTED\n                && pendingLaunchArgs != null) {\n            String args = pendingLaunchArgs;\n            pendingLaunchArgs = null;\n            launchGameNow(args);\n        } else {\n            pendingLaunchArgs = null;\n            showStorageError(\"需要允许访问共享存储，Xash3D 引擎才能读取 Gunmod 资源包。\");\n        }\n    }\n\n    private void showStorageError(String detail) {\n        new AlertDialog.Builder(this)\n            .setTitle(R.string.assets_error_title)\n            .setMessage(getString(R.string.assets_error_message, detail))\n            .setPositiveButton(R.string.ok, null)\n            .show();\n    }\n\n    // The engine runs under a different Android UID, so its native filesystem\n    // cannot read this launcher's private files directory. Use Xash3D's shared\n    // working directory instead; Android storage access is requested above.\n    private java.io.File installGunmodPak() throws java.io.IOException {\n        java.io.File xashDir = new java.io.File(Environment.getExternalStorageDirectory(), \"xash\");\n        if (!xashDir.isDirectory() && !xashDir.mkdirs()) {\n            throw new java.io.IOException(\"无法创建共享目录: \" + xashDir.getAbsolutePath());\n        }\n        java.io.File target = new java.io.File(xashDir, \"gunmod-extras.pak\");\n        try (java.io.InputStream input = getAssets().open(\"extras.pak\");\n             java.io.FileOutputStream output = new java.io.FileOutputStream(target)) {\n            byte[] buffer = new byte[64 * 1024];\n            int count;\n            while ((count = input.read(buffer)) != -1) output.write(buffer, 0, count);\n            output.flush();\n        }\n        if (target.length() < 12 || !target.canRead()) {\n            throw new java.io.IOException(\"Gunmod extras.pak 缺失、不完整或不可读\");\n        }\n        return target;\n    }\n\n    private void launchGameNow(String argv) {\n        String pkg = TEST_ENGINE_PACKAGE;\n        try {\n            getPackageManager().getPackageInfo(pkg, 0);\n        } catch (PackageManager.NameNotFoundException e) {\n            pkg = ENGINE_PACKAGE;\n            try {\n                getPackageManager().getPackageInfo(pkg, 0);\n            } catch (PackageManager.NameNotFoundException ex) {\n                new AlertDialog.Builder(this)\n                    .setTitle(R.string.engine_not_found_title)\n                    .setMessage(R.string.engine_not_found_msg)\n                    .setPositiveButton(R.string.download, (dialog, which) ->\n                        startActivity(new Intent(Intent.ACTION_VIEW,\n                            Uri.parse(\"https://github.com/FWGS/xash3d-fwgs/releases/tag/continuous\"))))\n                    .setNegativeButton(R.string.cancel, null)\n                    .show();\n                return;\n            }\n        }\n\n        java.io.File gunmodPak;\n        try {\n            gunmodPak = installGunmodPak();\n        } catch (java.io.IOException e) {\n            showStorageError(e.getMessage());\n            return;\n        }\n\n        Intent intent = new Intent();\n        intent.setComponent(new ComponentName(pkg, \"su.xash.engine.XashActivity\"));\n        // The installed base game directory is \"valve\"; \"featureful\" is not\n        // a real directory in the user's Xash3D data tree.\n        intent.putExtra(\"gamedir\", \"valve\");\n        intent.putExtra(\"gamelibdir\", getApplicationInfo().nativeLibraryDir);\n        intent.putExtra(\"argv\", argv);\n        intent.putExtra(\"package\", getPackageName());\n        intent.putExtra(\"pakfile\", gunmodPak.getAbsolutePath());\n        intent.setFlags(Intent.FLAG_ACTIVITY_NEW_TASK);\n        startActivity(intent);\n    }\n}\n"

def replace_once(text: str, old: str, new: str, label: str) -> str:
    if new in text:
        return text
    if text.count(old) != 1:
        raise SystemExit(f"{label}: expected one anchor, found {text.count(old)}")
    return text.replace(old, new, 1)

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    for path in (JAVA, GRADLE, MANIFEST):
        if not path.is_file():
            raise SystemExit(f"Missing Android project file: {path}")

    gradle = GRADLE.read_text(encoding="utf-8")
    gradle_new = replace_once(gradle, "applicationId 'su.xash.featureful'", "applicationId 'com.cgjfmgslcjc.gunmod'", "Android applicationId")
    if "namespace 'su.xash.featureful'" not in gradle_new:
        raise SystemExit("Keep Java/R namespace su.xash.featureful; only the installed applicationId changes")

    manifest = MANIFEST.read_text(encoding="utf-8")
    manifest_new = replace_once(manifest, 'android:value="featureful"', 'android:value="valve"', "Xash3D default game directory")
    permission_block = '''    <uses-permission android:name="android.permission.WRITE_EXTERNAL_STORAGE" android:maxSdkVersion="29" />
    <uses-permission android:name="android.permission.MANAGE_EXTERNAL_STORAGE" />
'''
    if "android.permission.MANAGE_EXTERNAL_STORAGE" not in manifest_new:
        manifest_new = replace_once(manifest_new, "    <application", permission_block + "    <application", "shared-storage permissions")

    current_java = JAVA.read_text(encoding="utf-8")
    if args.check:
        if "applicationId 'com.cgjfmgslcjc.gunmod'" not in gradle_new:
            raise SystemExit("Gunmod applicationId transformation is invalid")
        if "android.permission.MANAGE_EXTERNAL_STORAGE" not in manifest_new or 'android:value="valve"' not in manifest_new:
            raise SystemExit("Gunmod manifest transformation is invalid")
        required = ('Environment.getExternalStorageDirectory()', 'putExtra(\"pakfile\", gunmodPak.getAbsolutePath())', 'putExtra("gamedir", "valve")')
        if not all(token in EXPECTED_JAVA for token in required):
            raise SystemExit("Gunmod MainActivity launch implementation is incomplete")
    else:
        if gradle_new != gradle: GRADLE.write_text(gradle_new, encoding="utf-8")
        if manifest_new != manifest: MANIFEST.write_text(manifest_new, encoding="utf-8")
        if current_java != EXPECTED_JAVA: JAVA.write_text(EXPECTED_JAVA, encoding="utf-8")
    STRINGS = BASE / "src/main/res/values/strings.xml"
    strings = STRINGS.read_text(encoding="utf-8")
    required_strings = {
        "assets_error_title": "Gunmod 资源不可用",
        "assets_error_message": "无法安装 Gunmod 资源包：%1$s",
    }
    for name, value in required_strings.items():
        import re
        pattern = rf'<string name="{name}">.*?</string>'
        replacement = f'<string name="{name}">{value}</string>'
        if re.search(pattern, strings):
            strings = re.sub(pattern, replacement, strings, count=1)
        else:
            strings = strings.replace("</resources>", f"    {replacement}\\n</resources>", 1)
    if not args.check:
        STRINGS.write_text(strings, encoding="utf-8")
    elif not all(f'name="{name}"' in strings for name in required_strings):
        raise SystemExit("Gunmod launcher asset error strings are missing")
    print("OK: " + ("validated" if args.check else "applied") + " Gunmod package ID and Xash3D shared-resource launch fix")
    return 0

if __name__ == "__main__":
    sys.exit(main())
