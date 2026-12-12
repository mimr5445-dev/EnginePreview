package dev.mimr5445.rm;

import android.app.Activity;
import android.os.Bundle;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;

public final class SettingsActivity extends Activity {
    private interface ChoiceCallback {
        void choose(int index);
    }

    private EngineSettings settings;
    private boolean arabic;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        settings = EngineSettings.load(this);
        arabic = settings.isArabic();
        setContentView(buildContent());
        hideSystemBars();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            hideSystemBars();
        }
    }

    private View buildContent() {
        LinearLayout content = Ui.vertical(this);
        content.setPadding(Ui.dp(this, 22), Ui.dp(this, 18),
            Ui.dp(this, 22), Ui.dp(this, 18));
        content.setBackgroundColor(Ui.BACKGROUND);
        content.setLayoutDirection(arabic ? View.LAYOUT_DIRECTION_RTL
                                          : View.LAYOUT_DIRECTION_LTR);
        Ui.addHeader(this, content,
            arabic ? "إعدادات المحرك" : "Engine settings",
            arabic ? "تُحفظ محلياً وتُطبق على التشغيل التالي"
                   : "Saved locally and applied on the next launch");

        addChoices(content, arabic ? "اللغة" : "Language",
            new String[]{"English", "العربية"},
            settings.language == EngineSettings.Language.ARABIC ? 1 : 0,
            index -> {
                settings.language = index == 1
                    ? EngineSettings.Language.ARABIC : EngineSettings.Language.ENGLISH;
                saveAndRecreate();
            });

        addChoices(content, arabic ? "جودة المؤثرات" : "Effects quality",
            arabic ? new String[]{"متوازنة", "عالية", "توفير الطاقة"}
                   : new String[]{"Balanced", "High", "Battery"},
            settings.quality.ordinal(),
            index -> {
                settings.quality = EngineSettings.Quality.values()[index];
                saveAndRecreate();
            });

        addSensitivity(content);

        addToggle(content, arabic ? "الصوت" : "Sound",
            arabic ? "تفعيل مؤثرات التطبيق"
                   : "Enable application sound effects",
            settings.soundEnabled,
            () -> {
                settings.soundEnabled = !settings.soundEnabled;
                saveAndRecreate();
            });
        addToggle(content, arabic ? "مؤشرات الأداء" : "Performance metrics",
            arabic ? "إظهار FPS وزمن الإطار والذاكرة"
                   : "Show FPS, frame time, and memory",
            settings.showPerformanceMetrics,
            () -> {
                settings.showPerformanceMetrics = !settings.showPerformanceMetrics;
                saveAndRecreate();
            });

        addChoices(content, arabic ? "لون الخلفية" : "Background",
            arabic ? new String[]{"ليلي", "رمادي", "غابة"}
                   : new String[]{"Midnight", "Slate", "Forest"},
            settings.background.ordinal(),
            index -> {
                settings.background = EngineSettings.Background.values()[index];
                saveAndRecreate();
            });

        LinearLayout actions = Ui.horizontal(this);
        Button reset = Ui.secondaryButton(this,
            arabic ? "استعادة الافتراضي" : "Reset defaults");
        reset.setOnClickListener(view -> {
            EngineSettings defaults = new EngineSettings();
            defaults.save(this);
            recreate();
        });
        actions.addView(reset, Ui.weightedWidth());
        Button back = Ui.button(this, arabic ? "رجوع" : "Back");
        back.setOnClickListener(view -> finish());
        LinearLayout.LayoutParams backParams = Ui.weightedWidth();
        backParams.setMarginStart(Ui.dp(this, 10));
        actions.addView(back, backParams);
        content.addView(actions, Ui.matchWidth());

        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(true);
        scroll.setBackgroundColor(Ui.BACKGROUND);
        scroll.addView(content, new ScrollView.LayoutParams(
            ScrollView.LayoutParams.MATCH_PARENT,
            ScrollView.LayoutParams.WRAP_CONTENT));
        return scroll;
    }

    private void addChoices(LinearLayout parent, String title, String[] labels,
                            int selected, ChoiceCallback callback) {
        LinearLayout panel = Ui.vertical(this);
        panel.setBackground(Ui.rounded(this, Ui.PANEL, 16));
        panel.setPadding(Ui.dp(this, 16), Ui.dp(this, 14),
            Ui.dp(this, 16), Ui.dp(this, 14));
        android.widget.TextView label = Ui.text(this, title, 16, Ui.TEXT, true);
        panel.addView(label);
        LinearLayout row = Ui.horizontal(this);
        row.setPadding(0, Ui.dp(this, 10), 0, 0);
        for (int index = 0; index < labels.length; ++index) {
            final int choice = index;
            Button button = index == selected
                ? Ui.button(this, labels[index]) : Ui.secondaryButton(this, labels[index]);
            button.setTextSize(13);
            button.setOnClickListener(view -> callback.choose(choice));
            LinearLayout.LayoutParams params = Ui.weightedWidth();
            if (index > 0) {
                params.setMarginStart(Ui.dp(this, 7));
            }
            row.addView(button, params);
        }
        panel.addView(row, Ui.matchWidth());
        parent.addView(panel, Ui.matchWidth());
        Ui.addSpace(parent, 10);
    }

    private void addSensitivity(LinearLayout parent) {
        LinearLayout panel = Ui.vertical(this);
        panel.setBackground(Ui.rounded(this, Ui.PANEL, 16));
        panel.setPadding(Ui.dp(this, 16), Ui.dp(this, 14),
            Ui.dp(this, 16), Ui.dp(this, 14));
        android.widget.TextView label = Ui.text(this,
            (arabic ? "حساسية الكاميرا: " : "Camera sensitivity: ") +
                settings.cameraSensitivityPercent + "%",
            16, Ui.TEXT, true);
        panel.addView(label);
        LinearLayout row = Ui.horizontal(this);
        row.setPadding(0, Ui.dp(this, 10), 0, 0);
        Button minus = Ui.secondaryButton(this, "−");
        minus.setOnClickListener(view -> {
            settings.cameraSensitivityPercent = Math.max(25,
                settings.cameraSensitivityPercent - 25);
            saveAndRecreate();
        });
        row.addView(minus, Ui.weightedWidth());
        Button plus = Ui.secondaryButton(this, "+");
        plus.setOnClickListener(view -> {
            settings.cameraSensitivityPercent = Math.min(300,
                settings.cameraSensitivityPercent + 25);
            saveAndRecreate();
        });
        LinearLayout.LayoutParams plusParams = Ui.weightedWidth();
        plusParams.setMarginStart(Ui.dp(this, 8));
        row.addView(plus, plusParams);
        panel.addView(row, Ui.matchWidth());
        parent.addView(panel, Ui.matchWidth());
        Ui.addSpace(parent, 10);
    }

    private void addToggle(LinearLayout parent, String title, String detail,
                           boolean enabled, Runnable action) {
        LinearLayout panel = Ui.card(this);
        LinearLayout row = Ui.horizontal(this);
        LinearLayout labels = Ui.vertical(this);
        labels.addView(Ui.text(this, title, 16, Ui.TEXT, true));
        android.widget.TextView detailView = Ui.text(this, detail, 13, Ui.MUTED, false);
        detailView.setPadding(0, Ui.dp(this, 4), Ui.dp(this, 8), 0);
        labels.addView(detailView);
        row.addView(labels, Ui.weightedWidth());
        Button toggle = enabled ? Ui.button(this, arabic ? "مفعل" : "ON")
                                : Ui.secondaryButton(this, arabic ? "متوقف" : "OFF");
        toggle.setOnClickListener(view -> action.run());
        row.addView(toggle);
        panel.addView(row, Ui.matchWidth());
        panel.setOnClickListener(view -> action.run());
        parent.addView(panel, Ui.matchWidth());
        Ui.addSpace(parent, 10);
    }

    private void saveAndRecreate() {
        settings.save(this);
        recreate();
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