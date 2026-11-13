package com.kreativekompas.kke;

import android.graphics.Rect;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.MotionEvent;
import android.view.View;
import android.view.accessibility.AccessibilityEvent;
import android.view.accessibility.AccessibilityManager;
import android.view.accessibility.AccessibilityNodeInfo;
import android.view.accessibility.AccessibilityNodeProvider;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * The game UI for TalkBack and the other Android accessibility services
 * (docs/ACCESSIBILITY.md "Android"): the engine's UI tree (kke/UiAccess.h,
 * the same one AccessKit gives screen readers on desktops) as virtual views
 * of the game's surface. TalkBack can then explore the menus by touch, read
 * each control, move between them with swipes and press them with a double
 * tap; captions and announcements are read out too.
 *
 * The engine keeps the tree as text (engine/src/AndroidAccess.cpp); this
 * reads it a few times a second while an accessibility service is on, and
 * hands back what the service asked for (press, focus, change a value),
 * which the engine does on its own thread.
 *
 * The obtain() factories and setBoundsInParent are deprecated from API 29-33
 * but the constructors that replace them start at API 30, above our API 28
 * floor: hence the suppression.
 */
@SuppressWarnings("deprecation")
final class KkeAccessibility extends View.AccessibilityDelegate {
    // The engine's side (AndroidAccess.cpp).
    static native String nativeTree();               // "version\n" + one line per node, or null
    static native void nativeAction(long id, int kind, double number, String text);
    static native void nativeSetActive(boolean active);
    static native String nativeTakeAnnouncement();   // null when none

    // nativeAction kinds: kke::ui::AccessKitBridge::Action::Kind.
    static final int FOCUS = 0, CLICK = 1, INCREMENT = 2, DECREMENT = 3, SET_VALUE = 4;
    // kke::ui::AccessRole, in its order.
    private static final String[] CLASS_OF_ROLE = {
        "android.view.View",          // Window
        "android.view.View",          // Document
        "android.app.Dialog",         // Dialog
        "android.widget.TextView",    // Alert
        "android.view.ViewGroup",     // Group
        "android.widget.TextView",    // Label
        "android.widget.TextView",    // Heading
        "android.widget.ImageView",   // Image
        "android.widget.Button",      // Button
        "android.widget.Button",      // Link
        "android.widget.TabWidget",   // Tab
        "android.widget.CheckBox",    // CheckBox
        "android.widget.RadioButton", // RadioButton
        "android.widget.SeekBar",     // Slider
        "android.widget.Spinner",     // ComboBox
        "android.widget.EditText",    // TextInput
        "android.widget.EditText",    // PasswordInput
        "android.widget.EditText",    // MultilineTextInput
        "android.widget.ProgressBar", // ProgressIndicator
    };
    private static final int ROLE_HEADING = 6, ROLE_SLIDER = 13, ROLE_PROGRESS = 18, ROLE_PASSWORD = 16;
    private static final int ROLE_TEXT = 15, ROLE_MULTILINE = 17;

    private static final class Node {
        long id;
        int role, flags, checked;
        float x, y, w, h;
        double number, min, max;
        long[] children = new long[0];
        String name = "", value = "";
        int parent = View.NO_ID; // virtual id; HOST for the root's children
        boolean focusable() { return (flags & 1) != 0; }
        boolean disabled() { return (flags & 2) != 0; }
        boolean hasNumber() { return (flags & 4) != 0; }
        boolean focused() { return (flags & 8) != 0; }
    }

    private static final int HOST = AccessibilityNodeProvider.HOST_VIEW_ID;

    private final View host;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final AccessibilityManager manager;
    private final Map<Long, Integer> virtualOf = new HashMap<>();
    private final Map<Integer, Node> nodes = new HashMap<>();
    private final List<Integer> top = new ArrayList<>();
    private int nextVirtual = 1;
    private String version = "";
    private int accessibilityFocus = View.NO_ID;
    private int hovered = View.NO_ID;

    private final AccessibilityNodeProvider provider = new AccessibilityNodeProvider() {
        @Override
        public AccessibilityNodeInfo createAccessibilityNodeInfo(int virtualId) {
            return info(virtualId);
        }

        @Override
        public boolean performAction(int virtualId, int action, Bundle arguments) {
            return perform(virtualId, action, arguments);
        }
    };

    private final Runnable poll = new Runnable() {
        @Override
        public void run() {
            boolean on = manager.isEnabled();
            try {
                nativeSetActive(on);
                if (on) {
                    refresh();
                    for (String said = nativeTakeAnnouncement(); said != null; said = nativeTakeAnnouncement()) {
                        host.announceForAccessibility(said);
                    }
                }
            } catch (UnsatisfiedLinkError e) {
                return; // the game's library didn't load (SDL shows why): nothing to read
            }
            handler.postDelayed(this, on ? 200 : 1000);
        }
    };

    private KkeAccessibility(View host) {
        this.host = host;
        this.manager = (AccessibilityManager) host.getContext().getSystemService(android.content.Context.ACCESSIBILITY_SERVICE);
    }

    /** Puts the game UI's tree on `surface` (the SDL surface); called once the game's library is loaded. */
    static void install(View surface) {
        if (surface == null) {
            return;
        }
        final KkeAccessibility a = new KkeAccessibility(surface);
        surface.setAccessibilityDelegate(a);
        surface.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_YES);
        // Touch exploration: TalkBack sends hover events; the node under the finger gets focus.
        surface.setOnHoverListener((v, event) -> a.hover(event));
        a.handler.post(a.poll);
    }

    @Override
    public AccessibilityNodeProvider getAccessibilityNodeProvider(View view) {
        return provider;
    }

    // Reads the engine's tree when its version changed and tells the service.
    private void refresh() {
        String text = nativeTree();
        if (text == null) {
            return;
        }
        int nl = text.indexOf('\n');
        String v = nl < 0 ? text : text.substring(0, nl);
        if (v.equals(version)) {
            return;
        }
        version = v;
        nodes.clear();
        top.clear();
        Map<Long, Node> byId = new HashMap<>();
        long rootId = 0;
        boolean first = true;
        for (String line : (nl < 0 ? "" : text.substring(nl + 1)).split("\n")) {
            if (line.isEmpty()) {
                continue;
            }
            String[] f = line.split("\t", -1);
            if (f.length < 14) {
                continue;
            }
            Node n = new Node();
            try {
                n.id = Long.parseLong(f[0]);
                n.role = Integer.parseInt(f[1]);
                n.flags = Integer.parseInt(f[2]);
                n.checked = Integer.parseInt(f[3]);
                n.x = Float.parseFloat(f[4]);
                n.y = Float.parseFloat(f[5]);
                n.w = Float.parseFloat(f[6]);
                n.h = Float.parseFloat(f[7]);
                n.number = Double.parseDouble(f[8]);
                n.min = Double.parseDouble(f[9]);
                n.max = Double.parseDouble(f[10]);
                if (!f[11].isEmpty()) {
                    String[] c = f[11].split(",");
                    n.children = new long[c.length];
                    for (int i = 0; i < c.length; ++i) {
                        n.children[i] = Long.parseLong(c[i]);
                    }
                }
            } catch (NumberFormatException e) {
                continue;
            }
            n.name = f[12];
            n.value = f[13];
            if (first) {
                rootId = n.id; // the window: the surface itself stands for it
                first = false;
            }
            byId.put(n.id, n);
        }
        Node root = byId.get(rootId);
        if (root != null) {
            for (long c : root.children) {
                addTree(byId, c, HOST);
            }
        }
        // A node that went away loses its accessibility focus.
        if (accessibilityFocus != View.NO_ID && !nodes.containsKey(accessibilityFocus)) {
            accessibilityFocus = View.NO_ID;
        }
        AccessibilityEvent e = AccessibilityEvent.obtain(AccessibilityEvent.TYPE_WINDOW_CONTENT_CHANGED);
        e.setContentChangeTypes(AccessibilityEvent.CONTENT_CHANGE_TYPE_SUBTREE);
        e.setPackageName(host.getContext().getPackageName());
        e.setSource(host);
        if (host.getParent() != null) {
            host.getParent().requestSendAccessibilityEvent(host, e);
        }
    }

    private void addTree(Map<Long, Node> byId, long id, int parent) {
        Node n = byId.get(id);
        if (n == null) {
            return;
        }
        Integer v = virtualOf.get(id);
        if (v == null) {
            v = nextVirtual++;
            virtualOf.put(id, v);
        }
        if (nodes.containsKey(v)) {
            return; // never twice (a malformed tree)
        }
        n.parent = parent;
        nodes.put(v, n);
        if (parent == HOST) {
            top.add(v);
        }
        for (long c : n.children) {
            addTree(byId, c, v);
        }
    }

    private AccessibilityNodeInfo info(int virtualId) {
        int[] at = new int[2];
        host.getLocationOnScreen(at);
        if (virtualId == HOST) {
            AccessibilityNodeInfo info = AccessibilityNodeInfo.obtain(host);
            host.onInitializeAccessibilityNodeInfo(info);
            for (int c : top) {
                info.addChild(host, c);
            }
            return info;
        }
        Node n = nodes.get(virtualId);
        if (n == null) {
            return null;
        }
        AccessibilityNodeInfo info = AccessibilityNodeInfo.obtain(host, virtualId);
        info.setPackageName(host.getContext().getPackageName());
        info.setClassName(n.role >= 0 && n.role < CLASS_OF_ROLE.length ? CLASS_OF_ROLE[n.role] : "android.view.View");
        info.setParent(host, n.parent);
        for (long c : n.children) {
            Integer v = virtualOf.get(c);
            if (v != null && nodes.containsKey(v)) {
                info.addChild(host, v);
            }
        }
        Rect r = new Rect(Math.round(n.x), Math.round(n.y), Math.round(n.x + n.w), Math.round(n.y + n.h));
        info.setBoundsInParent(r);
        r.offset(at[0], at[1]);
        info.setBoundsInScreen(r);
        info.setVisibleToUser(true);
        info.setEnabled(!n.disabled());
        boolean editable = n.role == ROLE_TEXT || n.role == ROLE_PASSWORD || n.role == ROLE_MULTILINE;
        if (editable) {
            info.setEditable(true);
            info.setPassword(n.role == ROLE_PASSWORD);
            info.setMultiLine(n.role == ROLE_MULTILINE);
            info.setHintText(n.name);
            info.setText(n.value);
            info.addAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_SET_TEXT);
        } else {
            info.setText(n.name);
            if (!n.value.isEmpty() && android.os.Build.VERSION.SDK_INT >= 30) {
                info.setStateDescription(n.value); // API 30
            }
        }
        info.setHeading(n.role == ROLE_HEADING);
        if (n.checked >= 0) {
            info.setCheckable(true);
            info.setChecked(n.checked == 1);
        }
        if (n.hasNumber() && (n.role == ROLE_SLIDER || n.role == ROLE_PROGRESS)) {
            info.setRangeInfo(AccessibilityNodeInfo.RangeInfo.obtain(AccessibilityNodeInfo.RangeInfo.RANGE_TYPE_FLOAT,
                    (float) n.min, (float) n.max, (float) n.number));
            if (n.role == ROLE_SLIDER && !n.disabled()) {
                info.addAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_SCROLL_FORWARD);
                info.addAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_SCROLL_BACKWARD);
                info.addAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_SET_PROGRESS);
            }
        }
        if (n.focusable()) {
            info.setFocusable(true);
            info.setFocused(n.focused());
            info.setClickable(!n.disabled());
            if (!n.disabled()) {
                info.addAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_CLICK);
            }
            info.addAction(n.focused() ? AccessibilityNodeInfo.AccessibilityAction.ACTION_CLEAR_FOCUS
                                       : AccessibilityNodeInfo.AccessibilityAction.ACTION_FOCUS);
        }
        info.setAccessibilityFocused(accessibilityFocus == virtualId);
        info.addAction(accessibilityFocus == virtualId ? AccessibilityNodeInfo.AccessibilityAction.ACTION_CLEAR_ACCESSIBILITY_FOCUS
                                                       : AccessibilityNodeInfo.AccessibilityAction.ACTION_ACCESSIBILITY_FOCUS);
        return info;
    }

    private boolean perform(int virtualId, int action, Bundle arguments) {
        if (virtualId == HOST) {
            return host.performAccessibilityAction(action, arguments);
        }
        Node n = nodes.get(virtualId);
        if (n == null) {
            return false;
        }
        switch (action) {
            case AccessibilityNodeInfo.ACTION_ACCESSIBILITY_FOCUS:
                if (accessibilityFocus == virtualId) {
                    return false;
                }
                if (accessibilityFocus != View.NO_ID) {
                    send(accessibilityFocus, AccessibilityEvent.TYPE_VIEW_ACCESSIBILITY_FOCUS_CLEARED);
                }
                accessibilityFocus = virtualId;
                host.invalidate();
                send(virtualId, AccessibilityEvent.TYPE_VIEW_ACCESSIBILITY_FOCUSED);
                // The game's own focus follows, so a gamepad or keyboard carries on from there.
                if (n.focusable()) {
                    nativeAction(n.id, FOCUS, 0, null);
                }
                return true;
            case AccessibilityNodeInfo.ACTION_CLEAR_ACCESSIBILITY_FOCUS:
                if (accessibilityFocus != virtualId) {
                    return false;
                }
                accessibilityFocus = View.NO_ID;
                send(virtualId, AccessibilityEvent.TYPE_VIEW_ACCESSIBILITY_FOCUS_CLEARED);
                return true;
            case AccessibilityNodeInfo.ACTION_FOCUS:
                nativeAction(n.id, FOCUS, 0, null);
                return n.focusable();
            case AccessibilityNodeInfo.ACTION_CLICK:
                if (n.disabled()) {
                    return false;
                }
                nativeAction(n.id, CLICK, 0, null);
                send(virtualId, AccessibilityEvent.TYPE_VIEW_CLICKED);
                return true;
            case AccessibilityNodeInfo.ACTION_SCROLL_FORWARD:
                nativeAction(n.id, INCREMENT, 0, null);
                return true;
            case AccessibilityNodeInfo.ACTION_SCROLL_BACKWARD:
                nativeAction(n.id, DECREMENT, 0, null);
                return true;
            default:
                break;
        }
        if (action == android.R.id.accessibilityActionSetProgress && arguments != null) {
            nativeAction(n.id, SET_VALUE, arguments.getFloat(AccessibilityNodeInfo.ACTION_ARGUMENT_PROGRESS_VALUE), null);
            return true;
        }
        if (action == AccessibilityNodeInfo.ACTION_SET_TEXT && arguments != null) {
            CharSequence t = arguments.getCharSequence(AccessibilityNodeInfo.ACTION_ARGUMENT_SET_TEXT_CHARSEQUENCE);
            nativeAction(n.id, SET_VALUE, Double.NaN, t != null ? t.toString() : "");
            return true;
        }
        return false;
    }

    private void send(int virtualId, int type) {
        AccessibilityEvent e = AccessibilityEvent.obtain(type);
        e.setPackageName(host.getContext().getPackageName());
        e.setSource(host, virtualId);
        Node n = nodes.get(virtualId);
        if (n != null) {
            e.getText().add(n.name);
            e.setClassName(n.role >= 0 && n.role < CLASS_OF_ROLE.length ? CLASS_OF_ROLE[n.role] : "android.view.View");
        }
        if (host.getParent() != null) {
            host.getParent().requestSendAccessibilityEvent(host, e);
        }
    }

    // Explore by touch: the smallest node under the finger, focusable ones first.
    private boolean hover(MotionEvent event) {
        if (!manager.isTouchExplorationEnabled()) {
            return false;
        }
        int found = View.NO_ID;
        float best = Float.MAX_VALUE;
        boolean bestFocusable = false;
        for (Map.Entry<Integer, Node> e : nodes.entrySet()) {
            Node n = e.getValue();
            if (event.getX() < n.x || event.getY() < n.y || event.getX() > n.x + n.w || event.getY() > n.y + n.h) {
                continue;
            }
            float area = n.w * n.h;
            boolean better = (n.focusable() && !bestFocusable) || (n.focusable() == bestFocusable && area < best);
            if (better && (n.focusable() || !n.name.isEmpty())) {
                found = e.getKey();
                best = area;
                bestFocusable = n.focusable();
            }
        }
        switch (event.getAction()) {
            case MotionEvent.ACTION_HOVER_ENTER:
            case MotionEvent.ACTION_HOVER_MOVE:
                if (found != hovered) {
                    int was = hovered;
                    hovered = found;
                    if (found != View.NO_ID) {
                        send(found, AccessibilityEvent.TYPE_VIEW_HOVER_ENTER);
                    }
                    if (was != View.NO_ID) {
                        send(was, AccessibilityEvent.TYPE_VIEW_HOVER_EXIT);
                    }
                }
                return true;
            case MotionEvent.ACTION_HOVER_EXIT:
                if (hovered != View.NO_ID) {
                    send(hovered, AccessibilityEvent.TYPE_VIEW_HOVER_EXIT);
                }
                hovered = View.NO_ID;
                return true;
            default:
                return false;
        }
    }
}
