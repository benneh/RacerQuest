// SPDX-License-Identifier: AGPL-3.0-or-later
package org.racerquest.app;

import android.app.Activity;
import android.app.Dialog;
import android.content.Context;
import android.graphics.Color;
import android.graphics.drawable.ColorDrawable;
import android.text.Editable;
import android.text.InputFilter;
import android.text.InputType;
import android.text.TextWatcher;
import android.util.Log;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.Window;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;
import java.text.Normalizer;

/**
 * Opens the headset's own keyboard for one line of text. Immersive apps have no
 * visible Android views, so an unseen field receives the text and the VR menu
 * shows it. The headset draws the keyboard and takes input focus while it is up.
 */
final class NameKeyboard {
    private final Activity activity;
    private Dialog dialog;
    private int serial;
    // "serial:phase:text". Phase is o (open), d (done), c (closed) or x (unavailable).
    private volatile String state = "0:c:";

    NameKeyboard(Activity activity) { this.activity = activity; }
    String state() { return state; }

    private void publish(int request, char phase, CharSequence text) {
        if (request == serial) state = request + ":" + phase + ":" + plain(text);
    }
    /** Accented letters become plain ones; the VR menu decides what else is allowed. */
    private static String plain(CharSequence text) {
        return Normalizer.normalize(text, Normalizer.Form.NFD).replaceAll("\\p{M}+", "")
                .replace('\n', ' ').replace('\r', ' ');
    }
    void open(int request, String text, int limit) { activity.runOnUiThread(() -> {
        dismiss();
        serial = request;
        publish(request, 'o', text);
        try { show(request, text, limit); }
        catch (RuntimeException error) {
            Log.e("RacerQuest", "NAME_KEYBOARD unavailable", error);
            publish(request, 'x', text);
            dismiss();
        }
    }); }
    void close() { activity.runOnUiThread(this::dismiss); }

    private void show(int request, String text, int limit) {
        EditText field = new EditText(activity) {
            @Override public boolean onKeyPreIme(int key, KeyEvent event) {
                if (key == KeyEvent.KEYCODE_BACK && event.getAction() == KeyEvent.ACTION_UP) {
                    finish(request, 'c', getText());
                    return true;
                }
                return super.onKeyPreIme(key, event);
            }
        };
        field.setSingleLine(true);
        field.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_WORDS
                | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        field.setImeOptions(EditorInfo.IME_ACTION_DONE | EditorInfo.IME_FLAG_NO_EXTRACT_UI
                | EditorInfo.IME_FLAG_NO_FULLSCREEN);
        field.setFilters(new InputFilter[]{new InputFilter.LengthFilter(limit)});
        field.setBackgroundColor(Color.TRANSPARENT);
        field.setTextColor(Color.TRANSPARENT);
        field.setCursorVisible(false);
        field.setText(text);
        field.setSelection(field.length());
        field.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int start, int count, int after) {}
            @Override public void onTextChanged(CharSequence s, int start, int before, int count) {}
            @Override public void afterTextChanged(Editable s) { publish(request, 'o', s); }
        });
        field.setOnEditorActionListener((view, action, event) -> {
            if (event != null && event.getAction() != KeyEvent.ACTION_DOWN) return true;
            finish(request, 'd', view.getText());
            return true;
        });
        dialog = new Dialog(activity);
        dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);
        dialog.setContentView(field);
        dialog.setOnCancelListener(ignored -> finish(request, 'c', field.getText()));
        Window window = dialog.getWindow();
        window.setBackgroundDrawable(new ColorDrawable(Color.TRANSPARENT));
        window.clearFlags(WindowManager.LayoutParams.FLAG_DIM_BEHIND);
        window.setGravity(Gravity.BOTTOM);
        window.setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE);
        dialog.show();
        field.requestFocus();
        // The field can only receive the keyboard once its window has focus.
        field.post(() -> request(field, request, 0));
    }
    private void request(EditText field, int request, int attempt) {
        if (request != serial || dialog == null) return;
        InputMethodManager input = (InputMethodManager) activity.getSystemService(Context.INPUT_METHOD_SERVICE);
        boolean shown = field.hasWindowFocus() && input.showSoftInput(field, 0);
        if (shown) { Log.i("RacerQuest", "NAME_KEYBOARD requested attempt=" + attempt); return; }
        if (attempt < 20) { field.postDelayed(() -> request(field, request, attempt + 1), 50); return; }
        Log.w("RacerQuest", "NAME_KEYBOARD did not open");
        finish(request, 'x', field.getText());
    }
    private void finish(int request, char phase, CharSequence text) {
        if (request != serial || dialog == null) return;
        publish(request, phase, text);
        Log.i("RacerQuest", "NAME_KEYBOARD finished phase=" + phase + " length=" + text.length());
        dismiss();
    }
    private void dismiss() {
        if (dialog == null) return;
        Dialog old = dialog;
        dialog = null;
        Window window = old.getWindow();
        InputMethodManager input = (InputMethodManager) activity.getSystemService(Context.INPUT_METHOD_SERVICE);
        if (window != null) input.hideSoftInputFromWindow(window.getDecorView().getWindowToken(), 0);
        if (!activity.isDestroyed()) old.dismiss();
    }
}
