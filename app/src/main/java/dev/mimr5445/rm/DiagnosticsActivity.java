package dev.mimr5445.rm;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Typeface;
import android.os.Bundle;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.File;

public final class DiagnosticsActivity extends Activity {
    private TextView reportView;
    private TextView pathView;
    private boolean arabic;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        EngineSettings settings = EngineSettings.load(this);
        arabic = settings.isArabic();

        LinearLayout content = Ui.vertical(this);
        content.setPadding(Ui.dp(this, 22), Ui.dp(this, 18),
            Ui.dp(this, 22), Ui.dp(this, 18));
        content.setBackgroundColor(Ui.BACKGROUND);
        content.setLayoutDirection(arabic ? View.LAYOUT_DIRECTION_RTL
                                          : View.LAYOUT_DIRECTION_LTR);
        Ui.addHeader(this, content,
            arabic ? "تشخيص RM" : "RM diagnostics",
            arabic ? "آخر تقرير كتبه عارض Vulkan"
                   : "Latest report written by the Vulkan viewport");

        LinearLayout actions = Ui.horizontal(this);
        Button refresh = Ui.button(this, arabic ? "تحديث" : "Refresh");
        refresh.setOnClickListener(view -> refreshReport());
        actions.addView(refresh, Ui.weightedWidth());
        Button share = Ui.secondaryButton(this, arabic ? "مشاركة" : "Share");
        share.setOnClickListener(view -> shareReport());
        LinearLayout.LayoutParams shareParams = Ui.weightedWidth();
        shareParams.setMarginStart(Ui.dp(this, 8));
        actions.addView(share, shareParams);
        Button back = Ui.secondaryButton(this, arabic ? "رجوع" : "Back");
        back.setOnClickListener(view -> finish());
        LinearLayout.LayoutParams backParams = Ui.weightedWidth();
        backParams.setMarginStart(Ui.dp(this, 8));
        actions.addView(back, backParams);
        content.addView(actions, Ui.matchWidth());
        Ui.addSpace(content, 12);

        pathView = Ui.text(this, "", 12, Ui.MUTED, false);
        content.addView(pathView, Ui.matchWidth());
        Ui.addSpace(content, 8);

        LinearLayout reportPanel = Ui.vertical(this);
        reportPanel.setBackground(Ui.rounded(this, Ui.PANEL, 16));
        reportPanel.setPadding(Ui.dp(this, 16), Ui.dp(this, 14),
            Ui.dp(this, 16), Ui.dp(this, 14));
        reportView = Ui.text(this, "", 13, Ui.TEXT, false);
        reportView.setTypeface(Typeface.MONOSPACE);
        reportView.setTextIsSelectable(true);
        reportPanel.addView(reportView);
        content.addView(reportPanel, Ui.matchWidth());
        Ui.addSpace(content, 12);
        TextView hint = Ui.text(this,
            arabic
                ? "إذا لم يوجد تقرير، شغّل مشهداً واضغط DIAG في أعلى عارض Vulkan. "
                    + "يكتب التطبيق التقرير كل ثانية أثناء فتح شاشة التشخيص."
                : "If no report exists, open a scene and tap DIAG in the Vulkan "
                    + "viewport. The app writes the report once per second while "
                    + "the diagnostics overlay is open.",
            13, Ui.MUTED, false);
        content.addView(hint, Ui.matchWidth());

        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(true);
        scroll.setBackgroundColor(Ui.BACKGROUND);
        scroll.addView(content, new ScrollView.LayoutParams(
            ScrollView.LayoutParams.MATCH_PARENT,
            ScrollView.LayoutParams.WRAP_CONTENT));
        setContentView(scroll);
        refreshReport();
        hideSystemBars();
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (reportView != null) {
            refreshReport();
        }
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            hideSystemBars();
        }
    }

    private void refreshReport() {
        String report = DiagnosticsStore.read(this);
        File file = DiagnosticsStore.availableReport(this);
        pathView.setText(file != null
            ? (arabic ? "المسار: " : "Path: ") + file.getAbsolutePath()
            : (arabic ? "لم يُنشأ ملف التقرير بعد" : "No report file has been created yet"));
        reportView.setText(report.isEmpty()
            ? (arabic ? "لا يوجد تقرير تشخيص متاح."
                      : "No diagnostics report is available.")
            : report);
    }

    private void shareReport() {
        String report = DiagnosticsStore.read(this);
        if (report.isEmpty()) {
            report = arabic ? "لا يوجد تقرير تشخيص متاح."
                            : "No diagnostics report is available.";
        }
        Intent share = new Intent(Intent.ACTION_SEND);
        share.setType("text/plain");
        share.putExtra(Intent.EXTRA_SUBJECT, "RM diagnostics");
        share.putExtra(Intent.EXTRA_TEXT, report);
        startActivity(Intent.createChooser(share,
            arabic ? "مشاركة تقرير RM" : "Share RM report"));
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