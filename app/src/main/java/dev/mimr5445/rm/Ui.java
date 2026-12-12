package dev.mimr5445.rm;

import android.app.Activity;
import android.content.Context;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.util.Locale;

/** Small dependency-free Android view toolkit for the engine shell. */
final class Ui {
    static final int BACKGROUND = Color.rgb(7, 12, 24);
    static final int PANEL = Color.rgb(18, 28, 48);
    static final int PANEL_ALT = Color.rgb(24, 36, 60);
    static final int ACCENT = Color.rgb(74, 198, 255);
    static final int TEXT = Color.rgb(235, 243, 255);
    static final int MUTED = Color.rgb(154, 172, 198);
    static final int SUCCESS = Color.rgb(95, 222, 164);
    static final int WARNING = Color.rgb(255, 193, 94);

    private Ui() {}

    static int dp(Context context, float value) {
        return Math.round(value * context.getResources().getDisplayMetrics().density);
    }

    static GradientDrawable rounded(Context context, int color, float radiusDp) {
        GradientDrawable drawable = new GradientDrawable();
        drawable.setColor(color);
        drawable.setCornerRadius(dp(context, radiusDp));
        return drawable;
    }

    static TextView text(Context context, String value, float sizeSp, int color, boolean bold) {
        TextView view = new TextView(context);
        view.setText(value);
        view.setTextSize(TypedValue.COMPLEX_UNIT_SP, sizeSp);
        view.setTextColor(color);
        view.setLineSpacing(0.0f, 1.12f);
        if (bold) {
            view.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        }
        return view;
    }

    static Button button(Context context, String label) {
        Button button = new Button(context);
        button.setText(label);
        button.setAllCaps(false);
        button.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
        button.setTextColor(Color.rgb(4, 17, 28));
        button.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        button.setBackground(rounded(context, ACCENT, 12));
        button.setMinHeight(dp(context, 48));
        button.setMinimumHeight(dp(context, 48));
        button.setPadding(dp(context, 16), dp(context, 8), dp(context, 16), dp(context, 8));
        return button;
    }

    static Button secondaryButton(Context context, String label) {
        Button button = button(context, label);
        button.setTextColor(TEXT);
        button.setBackground(rounded(context, PANEL_ALT, 12));
        return button;
    }

    static LinearLayout vertical(Context context) {
        LinearLayout layout = new LinearLayout(context);
        layout.setOrientation(LinearLayout.VERTICAL);
        return layout;
    }

    static LinearLayout horizontal(Context context) {
        LinearLayout layout = new LinearLayout(context);
        layout.setOrientation(LinearLayout.HORIZONTAL);
        layout.setGravity(Gravity.CENTER_VERTICAL);
        return layout;
    }

    static LinearLayout.LayoutParams matchWidth() {
        return new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
    }

    static LinearLayout.LayoutParams weightedWidth() {
        return new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.0f);
    }

    static LinearLayout card(Context context) {
        LinearLayout card = vertical(context);
        card.setBackground(rounded(context, PANEL, 18));
        card.setPadding(dp(context, 18), dp(context, 16), dp(context, 18), dp(context, 16));
        card.setClickable(true);
        card.setFocusable(true);
        TypedValue ripple = new TypedValue();
        if (context.getTheme().resolveAttribute(
                android.R.attr.selectableItemBackground, ripple, true)) {
            card.setForeground(context.getDrawable(ripple.resourceId));
        }
        return card;
    }

    static void addSpace(LinearLayout parent, int heightDp) {
        View space = new View(parent.getContext());
        parent.addView(space, new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, dp(parent.getContext(), heightDp)));
    }

    static View addHeader(Activity activity, LinearLayout parent,
                          String title, String subtitle) {
        LinearLayout header = vertical(activity);
        TextView titleView = text(activity, title, 29, TEXT, true);
        titleView.setLetterSpacing(0.02f);
        TextView subtitleView = text(activity, subtitle, 14, MUTED, false);
        subtitleView.setPadding(0, dp(activity, 4), 0, 0);
        header.addView(titleView);
        header.addView(subtitleView);
        parent.addView(header, matchWidth());
        addSpace(parent, 18);
        return header;
    }

    static void addPrimaryLine(Context context, LinearLayout card, String value) {
        TextView line = text(context, value, 13, ACCENT, true);
        line.setAllCaps(true);
        line.setLetterSpacing(0.08f);
        card.addView(line);
    }

    static String number(Locale locale, int value) {
        return String.format(locale, "%d", value);
    }
}
