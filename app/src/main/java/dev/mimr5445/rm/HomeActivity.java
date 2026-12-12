package dev.mimr5445.rm;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.os.Bundle;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

public final class HomeActivity extends Activity {
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        getWindow().addFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    }

    @Override
    protected void onResume() {
        super.onResume();
        EngineSettings settings = EngineSettings.load(this);
        setContentView(buildContent(settings));
        hideSystemBars();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            hideSystemBars();
        }
    }

    private View buildContent(EngineSettings settings) {
        final boolean arabic = settings.isArabic();
        LinearLayout content = Ui.vertical(this);
        content.setPadding(Ui.dp(this, 22), Ui.dp(this, 18),
            Ui.dp(this, 22), Ui.dp(this, 18));
        content.setBackgroundColor(Ui.BACKGROUND);
        content.setLayoutDirection(arabic ? View.LAYOUT_DIRECTION_RTL
                                          : View.LAYOUT_DIRECTION_LTR);

        Ui.addHeader(this, content,
            arabic ? "محرك RM" : "RM Engine",
            arabic ? "تطبيق المحرك ثلاثي الأبعاد • Vulkan وC++20"
                   : "Real-time 3D engine • Vulkan and C++20");

        LinearLayout status = Ui.card(this);
        status.setClickable(false);
        status.setFocusable(false);
        Ui.addPrimaryLine(this, status,
            arabic ? "حالة مساحة العمل" : "Workspace status");
        TextView statusText = Ui.text(this,
            DiagnosticsStore.summary(this, arabic), 15, Ui.TEXT, false);
        statusText.setPadding(0, Ui.dp(this, 8), 0, 0);
        status.addView(statusText);
        content.addView(status, Ui.matchWidth());
        Ui.addSpace(content, 14);

        LinearLayout scenes = createCard(
            arabic ? "مشاهد المحرك" : "Engine scenes",
            arabic ? SceneCatalog.engineScenes().size() + " مشاهد قابلة للتشغيل"
                   : SceneCatalog.engineScenes().size() + " runnable scenes",
            arabic ? "PBR، الأرض، التضاريس، المركبات والمؤثرات"
                   : "PBR, Earth, terrain, vehicles, and VFX",
            () -> openCatalog("scenes"));
        LinearLayout applications = createCard(
            arabic ? "التطبيقات" : "Applications",
            arabic ? SceneCatalog.applications().size() + " تطبيق"
                   : SceneCatalog.applications().size() + " application",
            arabic ? "قيادة الجبهة: حملة ومناوشات كاملة"
                   : "Frontline Command: campaign and skirmish",
            () -> openCatalog("apps"));
        addCardRow(content, scenes, applications);

        Ui.addSpace(content, 12);
        LinearLayout settingsCard = createCard(
            arabic ? "الإعدادات" : "Settings",
            arabic ? "اللغة والجودة والصوت والكاميرا"
                   : "Language, quality, sound, and camera",
            arabic ? qualityLabel(settings.quality, true) + " • " +
                         sensitivityLabel(settings.cameraSensitivityPercent, true)
                   : qualityLabel(settings.quality, false) + " • " +
                         sensitivityLabel(settings.cameraSensitivityPercent, false),
            () -> startActivity(new Intent(this, SettingsActivity.class)));
        LinearLayout diagnosticsCard = createCard(
            arabic ? "التشخيص" : "Diagnostics",
            arabic ? "التقرير وآخر قياس"
                   : "Report and latest measurements",
            arabic ? "عرض ومشاركة تقرير Vulkan"
                   : "View and share the Vulkan report",
            () -> startActivity(new Intent(this, DiagnosticsActivity.class)));
        addCardRow(content, settingsCard, diagnosticsCard);

        Ui.addSpace(content, 12);
        SceneCatalog.SceneInfo last = SceneCatalog.find(settings.lastScene);
        if (last == null) {
            last = SceneCatalog.engineScenes().get(0);
        }
        final SceneCatalog.SceneInfo lastScene = last;
        LinearLayout continueCard = createCard(
            arabic ? "متابعة التشغيل" : "Continue",
            lastScene.title(arabic),
            arabic ? "تشغيل آخر مشهد أو تطبيق"
                   : "Launch the most recent scene or application",
            () -> launchScene(lastScene.id));
        content.addView(continueCard, Ui.matchWidth());
        Ui.addSpace(content, 12);

        LinearLayout footer = Ui.horizontal(this);
        TextView version = Ui.text(this, "RM " + versionName() + " • C++20 / Vulkan",
            12, Ui.MUTED, false);
        footer.addView(version, Ui.weightedWidth());
        android.widget.Button about = Ui.secondaryButton(this,
            arabic ? "حول المحرك" : "About engine");
        about.setOnClickListener(view -> showAbout(arabic));
        footer.addView(about);
        content.addView(footer, Ui.matchWidth());

        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(true);
        scroll.setBackgroundColor(Ui.BACKGROUND);
        scroll.addView(content, new ScrollView.LayoutParams(
            ScrollView.LayoutParams.MATCH_PARENT, ScrollView.LayoutParams.WRAP_CONTENT));
        return scroll;
    }

    private LinearLayout createCard(String title, String headline, String detail,
                                    Runnable action) {
        LinearLayout card = Ui.card(this);
        Ui.addPrimaryLine(this, card, headline);
        TextView titleView = Ui.text(this, title, 21, Ui.TEXT, true);
        titleView.setPadding(0, Ui.dp(this, 7), 0, 0);
        card.addView(titleView);
        TextView detailView = Ui.text(this, detail, 13, Ui.MUTED, false);
        detailView.setPadding(0, Ui.dp(this, 6), 0, 0);
        card.addView(detailView);
        card.setOnClickListener(view -> action.run());
        return card;
    }

    private void addCardRow(LinearLayout parent, LinearLayout first,
                            LinearLayout second) {
        LinearLayout row = Ui.horizontal(this);
        row.setBaselineAligned(false);
        LinearLayout.LayoutParams firstParams = Ui.weightedWidth();
        firstParams.setMarginEnd(Ui.dp(this, 6));
        LinearLayout.LayoutParams secondParams = Ui.weightedWidth();
        secondParams.setMarginStart(Ui.dp(this, 6));
        row.addView(first, firstParams);
        row.addView(second, secondParams);
        parent.addView(row, Ui.matchWidth());
    }

    private void openCatalog(String mode) {
        Intent intent = new Intent(this, CatalogActivity.class);
        intent.putExtra(SceneCatalog.EXTRA_CATALOG_MODE, mode);
        startActivity(intent);
    }

    private void launchScene(String id) {
        EngineSettings settings = EngineSettings.load(this);
        settings.lastScene = id;
        settings.save(this);
        Intent intent = new Intent();
        intent.setClassName(getPackageName(), "android.app.NativeActivity");
        intent.putExtra(SceneCatalog.EXTRA_SCENE, id);
        intent.addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP);
        startActivity(intent);
    }

    private String versionName() {
        try {
            return getPackageManager().getPackageInfo(getPackageName(), 0).versionName;
        } catch (Exception ignored) {
            return "0.2.0-dev";
        }
    }

    private void showAbout(boolean arabic) {
        String message = arabic
            ? "RM محرك ألعاب وتطبيقات ثلاثي الأبعاد مكتوب بـC++20 وVulkan.\n\n"
                + "تطبيق المحرك يوفر إدارة مشاهد، خامات PBR، أرضاً وتضاريس، مركبات، "
                + "مؤثرات، إعدادات محفوظة وتشخيصاً مباشراً.\n\n"
                + "التحقق على الجهاز والقياسات الفعلية موثقة بصورة منفصلة عن بناء APK."
            : "RM is a C++20 and Vulkan 3D engine for games and applications.\n\n"
                + "The engine app provides scene management, PBR materials, Earth and "
                + "terrain, vehicles, VFX, persistent settings, and live diagnostics.\n\n"
                + "Physical-device verification and performance measurements remain "
                + "separate evidence from an APK build.";
        new AlertDialog.Builder(this)
            .setTitle(arabic ? "حول RM" : "About RM")
            .setMessage(message)
            .setPositiveButton(arabic ? "حسناً" : "OK", null)
            .show();
    }

    private static String qualityLabel(EngineSettings.Quality quality, boolean arabic) {
        if (quality == EngineSettings.Quality.HIGH) {
            return arabic ? "جودة عالية" : "High quality";
        }
        if (quality == EngineSettings.Quality.BATTERY) {
            return arabic ? "توفير الطاقة" : "Battery saver";
        }
        return arabic ? "جودة متوازنة" : "Balanced quality";
    }

    private static String sensitivityLabel(int value, boolean arabic) {
        return (arabic ? "حساسية الكاميرا " : "Camera sensitivity ") + value + "%";
    }

    private void hideSystemBars() {
        getWindow().getDecorView().setSystemUiVisibility(
            View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
    }
}