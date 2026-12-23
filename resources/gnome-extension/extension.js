import Gio from 'gi://Gio';
import GLib from 'gi://GLib';
import * as Main from 'resource:///org/gnome/shell/ui/main.js';
import {Extension} from 'resource:///org/gnome/shell/extensions/extension.js';

const PATH = '/io/github/oguzhan_ozi/LosslessScalingLinux';
const NAME = 'io.github.oguzhan_ozi.LosslessScalingLinux';
const OVERLAY_TITLE = 'Lossless Scaling Overlay';

// Placement: origin of the captured buffer, then the window without its shadow, in desktop coordinates.
// visible is false while something covers the window or it is being moved: the app then shows nothing.
const IFACE = `<node><interface name="${NAME}">
<method name="Follow"><arg type="t" name="windowId" direction="out"/></method>
<method name="Unfollow"/>
<signal name="Placement">
<arg type="i" name="bufferX"/><arg type="i" name="bufferY"/>
<arg type="i" name="x"/><arg type="i" name="y"/><arg type="i" name="width"/><arg type="i" name="height"/>
<arg type="b" name="visible"/>
</signal></interface></node>`;

export default class LosslessScalingHelper extends Extension {
    enable() {
        this._dbus = Gio.DBusExportedObject.wrapJSObject(IFACE, this);
        this._dbus.export(Gio.DBus.session, PATH);
    }

    disable() {
        this.Unfollow();
        this._dbus.unexport();
        this._dbus = null;
    }

    FollowAsync(_params, invocation) {
        this.Unfollow();
        const win = global.display.focus_window;
        invocation.return_value(new GLib.Variant('(t)', [win ? win.get_id() : 0]));
        if (!win)
            return;

        this._window = win;
        this._client = invocation.get_sender();
        this._watch = Gio.bus_watch_name(Gio.BusType.SESSION, this._client, 0, null, () => this.Unfollow());

        const update = () => this._queueUpdate();
        const on = (object, signals) => signals.forEach(s => this._signals.push([object, object.connect(s, update)]));
        this._signals = [];
        on(win, ['position-changed', 'size-changed', 'workspace-changed', 'notify::minimized']);
        on(global.display, ['restacked']);
        on(global.window_manager, ['map', 'destroy', 'minimize', 'unminimize', 'switch-workspace']);
        on(Main.overview, ['showing', 'hidden']);
        this._signals.push([win, win.connect('unmanaging', () => this.Unfollow())]);
        this._signals.push([global.display, global.display.connect('grab-op-begin', (_d, w) => {
            if (w === this._window) {
                this._moving = true;
                this._update();
            }
        })]);
        this._signals.push([global.display, global.display.connect('grab-op-end', () => {
            this._moving = false;
            this._queueUpdate();
        })]);
        this._update();
    }

    Unfollow() {
        this._signals?.forEach(([object, id]) => object.disconnect(id));
        if (this._watch)
            Gio.bus_unwatch_name(this._watch);
        if (this._idle)
            GLib.source_remove(this._idle);
        this._signals = this._window = this._client = this._last = null;
        this._watch = this._idle = 0;
        this._moving = false;
    }

    _queueUpdate() {
        this._idle ||= GLib.idle_add(GLib.PRIORITY_HIGH_IDLE, () => {
            this._idle = 0;
            this._update();
            return GLib.SOURCE_REMOVE;
        });
    }

    _isUncovered(frame) {
        const actors = global.get_window_actors(); // bottom to top, menus and tooltips included
        const own = actors.findIndex(a => a.meta_window === this._window);
        return own >= 0 && !actors.slice(own + 1).some(a =>
            a.visible && a.meta_window && a.meta_window.title !== OVERLAY_TITLE &&
            a.meta_window.get_frame_rect().overlap(frame));
    }

    _update() {
        const win = this._window;
        if (!win)
            return;
        const buffer = win.get_buffer_rect();
        const frame = win.get_frame_rect();
        const visible = !this._moving && !win.minimized && win.showing_on_its_workspace() &&
            win.located_on_workspace(global.workspace_manager.get_active_workspace()) &&
            !Main.overview.visible && this._isUncovered(frame);
        const placement = [buffer.x, buffer.y, frame.x, frame.y, frame.width, frame.height, visible];
        if (this._last?.every((v, i) => v === placement[i]))
            return;
        this._last = placement;
        Gio.DBus.session.emit_signal(this._client, PATH, NAME, 'Placement', new GLib.Variant('(iiiiiib)', placement));
    }
}
