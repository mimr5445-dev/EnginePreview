package dev.mimr5445.rm;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.util.List;

public final class CatalogActivity extends Activity {
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        EngineSettings settings = EngineSettings.load(this);
        String mode = getIntent().getStringExtra(SceneCatalog.EXTRA_CATALOG_MODE);
        boolean applications = "apps".equals(mode);
        final boolean arabic = settings.isArabic();

        LinearLayout content = Ui.vertical(this);
        content.setPadding(Ui.dp(this, 22), Ui.dp(this, 18),
            Ui.dp(this, 22), Ui.dp(this, 18));
        content.setBackgroundColor(Ui.BACKGROUND);
        content.setLayoutDirection(arabic ? View.LAYOUT_DIRECTION_RTL
                                          : View.LAYOUT_DIRECTION_LTR);

        Ui.addHeader(this, content,
            applications ? (arabic ? "التطبيقات" : "Applications")
                         : (arabic ? "مشاهد المحرك" : "Engine scenes"),
            applications
                ? (arabic ? "تطبيقات مستقلة تستخدم نواة RM"
                           : "Standalone applications built on the RM core")
                : (arabic ? "اختر مشهداً لتشغيله في عارض Vulkan"
                           : "Select a scene to run in the Vulkan viewport"));

        List<SceneCatalog.SceneInfo> scenes = applications
            ? SceneCatalog.applications() : SceneCatalog.engineScenes();
        for (SceneCatalog.SceneInfo scene : scenes) {
            LinearLayout card = Ui.card(this);
            Ui.addPrimaryLine(this, card,
                applications ? (arabic ? "تطبيق RM" : "RM application")
                             : (arabic ? "مشهد Vulkan" : "Vulkan scene"));
            TextView title = Ui.text(this, scene.title(arabic), 22, Ui.TEXT, true);
            title.setPadding(0, Ui.dp(this, 7), 0, 0);
            card.addView(title);
            TextView summary = Ui.text(this, scene.summary(arabic), 14, Ui.MUTED, false);
            summary.setPadding(0, Ui.dp(this, 6), 0, Ui.dp(this, 10));
            card.addView(summary);
            Button open = Ui.button(this,
                applications ? (arabic ? "تشغيل التطبيق" : "Launch application")
                             : (arabic ? "تشغيل المشهد" : "Open scene"));
            open.setOnClickListener(view -> launchScene(scene.id));
            card.setOnClickListener(view -> launchScene(scene.id));
            card.addView(open);
            content.addView(card, Ui.matchWidth());
            Ui.addSpace(content, 12);
        }

        Button back = Ui.secondaryButton(this, arabic ? "رجوع" : "Back");
        back.setOnClickListener(view -> finish());
        content.addView(back, Ui.matchWidth());

        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(true);
        scroll.setBackgroundColor(Ui.BACKGROUND);
        scroll.addView(content, new ScrollView.LayoutParams(
            ScrollView.LayoutParams.MATCH_PARENT,
            ScrollView.LayoutParams.WRAP_CONTENT));
        setContentView(scroll);
        hideSystemBars();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            hideSystemBars();
        }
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