import Clutter from 'gi://Clutter';
import Gio from 'gi://Gio';
import GLib from 'gi://GLib';
import Pango from 'gi://Pango';
import Shell from 'gi://Shell';
import St from 'gi://St';

import {Extension} from 'resource:///org/gnome/shell/extensions/extension.js';
import * as Main from 'resource:///org/gnome/shell/ui/main.js';
import * as PanelMenu from 'resource:///org/gnome/shell/ui/panelMenu.js';
import * as PopupMenu from 'resource:///org/gnome/shell/ui/popupMenu.js';

const DESKTOP_ID = 'io.github.zenithmonitor.ZenithMonitor.desktop';
const DIM = 150;
const BAR_WIDTH = 88;
const STALE_AFTER_SECONDS = 6;
const METER_COLORS = [[10, 132, 255], [191, 90, 242], [64, 200, 224]];

function isNumber(value) {
    return typeof value === 'number' && Number.isFinite(value);
}

function clampPercent(value) {
    return isNumber(value) ? Math.max(0, Math.min(100, value)) : null;
}

function formatPercent(value) {
    return isNumber(value) ? `${Math.round(clampPercent(value))}%` : '--';
}

function padPercent(value) {
    return isNumber(value) ? `${String(Math.round(clampPercent(value))).padStart(2, '\u2007')}%` : '--';
}

function formatBytes(value) {
    if (!isNumber(value))
        return '--';
    const units = ['B', 'KiB', 'MiB', 'GiB', 'TiB'];
    let amount = Math.max(0, value);
    let unit = 0;
    while (amount >= 1024 && unit < units.length - 1) {
        amount /= 1024;
        unit++;
    }
    return `${amount.toFixed(unit === 0 ? 0 : 1)} ${units[unit]}`;
}

function formatRate(value) {
    if (!isNumber(value))
        return '--';
    const units = ['B', 'K', 'M', 'G', 'T'];
    let amount = Math.max(0, value);
    let unit = 0;
    while (amount >= 1024 && unit < units.length - 1) {
        amount /= 1024;
        unit++;
    }
    const digits = unit === 0 || amount >= 100 ? 0 : 1;
    return `${amount.toFixed(digits)}${units[unit]}/s`;
}

function formatTemperature(value) {
    return isNumber(value) ? `${Math.round(value)}°C` : '--';
}

function formatDuration(seconds) {
    const total = Math.max(0, Math.floor(seconds ?? 0));
    const days = Math.floor(total / 86400);
    const hours = Math.floor((total % 86400) / 3600);
    const minutes = Math.floor((total % 3600) / 60);
    if (days)
        return `${days}天 ${hours}小时`;
    if (hours)
        return `${hours}小时 ${minutes}分钟`;
    return `${minutes}分钟`;
}

function formatEtaShort(seconds) {
    if (!isNumber(seconds) || seconds <= 0)
        return '';
    const total = Math.floor(seconds);
    if (total < 60)
        return '<1分';
    const hours = Math.floor(total / 3600);
    const minutes = Math.floor((total % 3600) / 60);
    return hours > 0 ? `${hours}小时${minutes}分` : `${minutes}分`;
}

function roundedRect(cr, x, y, width, height, radius) {
    const r = Math.min(radius, width / 2, height / 2);
    cr.newSubPath();
    cr.arc(x + width - r, y + r, r, -Math.PI / 2, 0);
    cr.arc(x + width - r, y + height - r, r, 0, Math.PI / 2);
    cr.arc(x + r, y + height - r, r, Math.PI / 2, Math.PI);
    cr.arc(x + r, y + r, r, Math.PI, 1.5 * Math.PI);
    cr.closePath();
}

function dimmed(label) {
    label.opacity = DIM;
    return label;
}

export default class ZenithMonitorExtension extends Extension {
    enable() {
        this._snapshot = null;
        this._meterValues = [null, null, null];
        this._openTimer = 0;
        this._closeWatchTimer = 0;
        this._outsideSince = 0;
        this._signals = [];
        this._rows = {};

        this._indicator = new PanelMenu.Button(0.5, this.metadata.name, false);
        this._indicator.track_hover = true;
        const box = new St.BoxLayout({style_class: 'zenith-panel-box', y_align: Clutter.ActorAlign.CENTER});
        this._meter = new St.DrawingArea({style_class: 'zenith-panel-meter', y_align: Clutter.ActorAlign.CENTER});
        this._meter.connect('repaint', area => this._paintMeter(area));
        this._panelLabel = new St.Label({
            text: 'Zenith',
            style_class: 'zenith-panel-label',
            y_align: Clutter.ActorAlign.CENTER,
        });
        box.add_child(this._meter);
        box.add_child(this._panelLabel);
        this._indicator.add_child(box);

        this._buildMenu();
        this._connect(this._indicator, 'notify::hover', () => this._onHoverChanged());
        this._connect(this._indicator.menu.actor, 'notify::hover', () => this._onHoverChanged());
        this._connect(this._indicator.menu, 'open-state-changed', (_menu, open) => {
            if (open) {
                this._autostartItem.setToggleState(this._autostartFile().query_exists(null));
                this._startCloseWatch();
            } else {
                this._stopCloseWatch();
            }
        });
        this._connect(this._indicator, 'button-press-event', (_actor, event) => {
            if (event.get_button() !== Clutter.BUTTON_PRIMARY)
                return Clutter.EVENT_PROPAGATE;
            this._indicator.menu.close();
            this._launchDashboard();
            return Clutter.EVENT_STOP;
        });

        Main.panel.addToStatusArea(this.uuid, this._indicator);
        this._writeMarker();
        this._refresh();
        this._pollTimer = GLib.timeout_add_seconds(GLib.PRIORITY_DEFAULT, 1, () => {
            this._refresh();
            return GLib.SOURCE_CONTINUE;
        });
    }

    disable() {
        for (const [object, id] of this._signals)
            object.disconnect(id);
        this._signals = [];
        for (const timerName of ['_pollTimer', '_openTimer', '_closeWatchTimer']) {
            if (this[timerName]) {
                GLib.source_remove(this[timerName]);
                this[timerName] = 0;
            }
        }
        if (!Main.sessionMode.isLocked)
            this._removeMarker();
        this._indicator?.destroy();
        this._indicator = null;
        this._meter = null;
        this._panelLabel = null;
        this._rows = null;
        this._snapshot = null;
    }

    _connect(object, signal, callback) {
        this._signals.push([object, object.connect(signal, callback)]);
    }

    _resolveBinPath() {
        const localBin = GLib.build_filenamev([GLib.get_home_dir(), '.local', 'bin', 'zenith-monitor']);
        if (GLib.file_test(localBin, GLib.FileTest.IS_EXECUTABLE))
            return localBin;
        return 'zenith-monitor';
    }

    _buildMenu() {
        const section = new PopupMenu.PopupMenuSection();
        const column = new St.BoxLayout({vertical: true, x_expand: true, style_class: 'zenith-popup'});

        const header = new St.BoxLayout({style_class: 'zenith-header', x_expand: true});
        const titles = new St.BoxLayout({vertical: true, x_expand: true});
        titles.add_child(new St.Label({text: 'Zenith Monitor', style_class: 'zenith-title'}));
        this._subtitle = dimmed(new St.Label({text: '', style_class: 'zenith-subtitle'}));
        this._subtitle.clutter_text.ellipsize = Pango.EllipsizeMode.END;
        titles.add_child(this._subtitle);
        const status = new St.BoxLayout({style_class: 'zenith-status', y_align: Clutter.ActorAlign.CENTER});
        this._statusDot = new St.Widget({style_class: 'zenith-status-dot', y_align: Clutter.ActorAlign.CENTER});
        this._statusLabel = new St.Label({text: '', style_class: 'zenith-status-label', y_align: Clutter.ActorAlign.CENTER});
        status.add_child(this._statusDot);
        status.add_child(this._statusLabel);
        header.add_child(titles);
        header.add_child(status);
        column.add_child(header);

        const rows = new St.BoxLayout({vertical: true, style_class: 'zenith-rows'});
        for (const [key, title] of [['cpu', 'CPU'], ['gpu', 'GPU'], ['memory', '内存'], ['battery', '电池'], ['swap', '交换']])
            rows.add_child(this._createBarRow(key, title));
        rows.add_child(this._createNetworkRow());
        column.add_child(rows);
        section.actor.add_child(column);

        const menu = this._indicator.menu;
        menu.addMenuItem(section);
        menu.addMenuItem(new PopupMenu.PopupSeparatorMenuItem());
        this._openItem = new PopupMenu.PopupMenuItem('打开完整监控');
        this._openItem.connect('activate', () => this._launchDashboard());
        menu.addMenuItem(this._openItem);
        this._autostartItem = new PopupMenu.PopupSwitchMenuItem('登录时自动启动', false);
        this._autostartItem.connect('toggled', (_item, state) => this._setAutostart(state));
        menu.addMenuItem(this._autostartItem);
        this._quitItem = new PopupMenu.PopupMenuItem('退出 Zenith Monitor');
        this._quitItem.connect('activate', () => this._quitApp());
        menu.addMenuItem(this._quitItem);
        menu.actor.track_hover = true;
    }

    _createBarRow(key, title) {
        const row = new St.BoxLayout({style_class: 'zenith-row'});
        const value = new St.Label({text: '--', style_class: 'zenith-row-value', y_align: Clutter.ActorAlign.CENTER});
        const track = new St.Widget({style_class: 'zenith-bar', y_align: Clutter.ActorAlign.CENTER});
        const fill = new St.Widget({style_class: `zenith-bar-fill zenith-fill-${key}`});
        track.add_child(fill);
        const detail = dimmed(new St.Label({
            text: '',
            style_class: 'zenith-row-detail',
            x_expand: true,
            y_align: Clutter.ActorAlign.CENTER,
        }));
        detail.clutter_text.ellipsize = Pango.EllipsizeMode.END;
        row.add_child(dimmed(new St.Label({text: title, style_class: 'zenith-row-key', y_align: Clutter.ActorAlign.CENTER})));
        row.add_child(value);
        row.add_child(track);
        row.add_child(detail);
        this._rows[key] = {row, value, fill, detail};
        return row;
    }

    _createNetworkRow() {
        const row = new St.BoxLayout({style_class: 'zenith-row'});
        const rates = new St.BoxLayout({style_class: 'zenith-rates', y_align: Clutter.ActorAlign.CENTER});
        const down = new St.Label({text: '↓ --', style_class: 'zenith-rate', x_expand: true});
        const up = new St.Label({text: '↑ --', style_class: 'zenith-rate', x_expand: true});
        rates.add_child(down);
        rates.add_child(up);
        const detail = dimmed(new St.Label({
            text: '',
            style_class: 'zenith-row-detail',
            x_expand: true,
            y_align: Clutter.ActorAlign.CENTER,
        }));
        detail.clutter_text.ellipsize = Pango.EllipsizeMode.END;
        row.add_child(dimmed(new St.Label({text: '网络', style_class: 'zenith-row-key', y_align: Clutter.ActorAlign.CENTER})));
        row.add_child(rates);
        row.add_child(detail);
        this._rows.network = {down, up, detail};
        return row;
    }

    _setRow(key, percentValue, detail, invertWarning = false) {
        const row = this._rows[key];
        const value = clampPercent(percentValue);
        row.value.text = formatPercent(value);
        row.detail.text = detail;
        const width = value === null ? 0 : Math.round(BAR_WIDTH * value / 100);
        row.fill.visible = width > 0;
        row.fill.set_style(`width: ${Math.max(width, 6)}px;`);
        row.fill.remove_style_class_name('zenith-fill-warning');
        row.fill.remove_style_class_name('zenith-fill-danger');
        if (value !== null) {
            if (invertWarning) {
                if (value <= 10)
                    row.fill.add_style_class_name('zenith-fill-danger');
                else if (value <= 20)
                    row.fill.add_style_class_name('zenith-fill-warning');
            } else {
                if (value >= 95)
                    row.fill.add_style_class_name('zenith-fill-danger');
                else if (value >= 85)
                    row.fill.add_style_class_name('zenith-fill-warning');
            }
        }
    }

    _paintMeter(area) {
        const cr = area.get_context();
        const [width, height] = area.get_surface_size();
        const fg = area.get_theme_node().get_foreground_color();
        const barWidth = Math.max(2, Math.floor((width - 4) / 3));
        const gap = (width - barWidth * 3) / 2;
        this._meterValues.forEach((value, index) => {
            const x = index * (barWidth + gap);
            roundedRect(cr, x, 0, barWidth, height, barWidth / 2);
            cr.setSourceRGBA(fg.red / 255, fg.green / 255, fg.blue / 255, 0.3);
            cr.fill();
            const level = clampPercent(value);
            if (level !== null && level >= 1) {
                const fill = Math.max(barWidth, height * level / 100);
                const [red, green, blue] = METER_COLORS[index];
                roundedRect(cr, x, height - fill, barWidth, fill, barWidth / 2);
                cr.setSourceRGBA(red / 255, green / 255, blue / 255, 1);
                cr.fill();
            }
        });
        cr.$dispose();
    }

    _pointerOver(actor) {
        if (!actor || !actor.visible)
            return false;
        const [x, y] = global.get_pointer();
        const [ax, ay] = actor.get_transformed_position();
        const [width, height] = actor.get_transformed_size();
        return x >= ax && x <= ax + width && y >= ay && y <= ay + height;
    }

    _pointerOverWidget() {
        return this._pointerOver(this._indicator) || this._pointerOver(this._indicator?.menu?.actor);
    }

    _onHoverChanged() {
        if (this._pointerOver(this._indicator)) {
            if (!this._indicator.menu.isOpen && !this._openTimer) {
                this._openTimer = GLib.timeout_add(GLib.PRIORITY_DEFAULT, 180, () => {
                    this._openTimer = 0;
                    if (this._pointerOver(this._indicator))
                        this._indicator.menu.open();
                    return GLib.SOURCE_REMOVE;
                });
            }
        } else if (this._openTimer) {
            GLib.source_remove(this._openTimer);
            this._openTimer = 0;
        }
    }

    _startCloseWatch() {
        this._outsideSince = 0;
        if (this._closeWatchTimer)
            return;
        this._closeWatchTimer = GLib.timeout_add(GLib.PRIORITY_DEFAULT, 150, () => {
            if (!this._indicator?.menu.isOpen) {
                this._closeWatchTimer = 0;
                return GLib.SOURCE_REMOVE;
            }
            if (this._pointerOverWidget()) {
                this._outsideSince = 0;
                return GLib.SOURCE_CONTINUE;
            }
            const now = GLib.get_monotonic_time();
            if (!this._outsideSince)
                this._outsideSince = now;
            if (now - this._outsideSince >= 450000) {
                this._indicator.menu.close();
                this._closeWatchTimer = 0;
                return GLib.SOURCE_REMOVE;
            }
            return GLib.SOURCE_CONTINUE;
        });
    }

    _stopCloseWatch() {
        if (this._closeWatchTimer) {
            GLib.source_remove(this._closeWatchTimer);
            this._closeWatchTimer = 0;
        }
        this._outsideSince = 0;
    }

    _runtimePath(name) {
        return GLib.build_filenamev([GLib.get_user_runtime_dir(), 'zenith-monitor', name]);
    }

    _writeMarker() {
        try {
            GLib.mkdir_with_parents(GLib.path_get_dirname(this._runtimePath('shell-extension.json')), 0o700);
            const pid = new Gio.Credentials().get_unix_pid();
            GLib.file_set_contents(this._runtimePath('shell-extension.json'), JSON.stringify({pid, version: 3}));
        } catch (error) {
            logError(error, 'Zenith Monitor could not publish its top-bar marker');
        }
    }

    _removeMarker() {
        try {
            Gio.File.new_for_path(this._runtimePath('shell-extension.json')).delete(null);
        } catch (_error) {
        }
    }

    _refresh() {
        try {
            const [ok, bytes] = GLib.file_get_contents(this._runtimePath('snapshot.json'));
            const data = ok ? JSON.parse(new TextDecoder().decode(bytes)) : null;
            const age = GLib.get_real_time() / 1e6 - (data?.sampled_at ?? 0);
            this._snapshot = data && age < STALE_AFTER_SECONDS ? data : null;
        } catch (_error) {
            this._snapshot = null;
        }
        this._render();
    }

    _render() {
        const data = this._snapshot;
        this._statusDot.set_style_class_name(data ? 'zenith-status-dot' : 'zenith-status-dot offline');
        this._statusLabel.text = data ? '实时' : '未运行';
        this._quitItem.visible = Boolean(data);
        this._openItem.label.text = data ? '打开完整监控' : '启动 Zenith Monitor';
        if (!data) {
            this._meterValues = [null, null, null];
            this._meter.queue_repaint();
            this._panelLabel.text = 'Zenith';
            this._subtitle.text = '后台未运行 · 单击启动';
            this._rows.battery.row.visible = false;
            for (const key of ['cpu', 'gpu', 'memory', 'swap'])
                this._setRow(key, null, '');
            this._rows.network.down.text = '↓ --';
            this._rows.network.up.text = '↑ --';
            this._rows.network.detail.text = '';
            return;
        }

        const cpu = data.cpu ?? {};
        const gpu = data.gpu;
        const memory = data.memory ?? {};
        const battery = data.battery;
        const swap = data.swap ?? {};
        const network = data.network ?? {};

        this._meterValues = [cpu.percent, gpu?.percent ?? null, memory.percent];
        this._meter.queue_repaint();
        this._panelLabel.text = `CPU ${padPercent(cpu.percent)}  内存 ${padPercent(memory.percent)}`;
        const load = Array.isArray(cpu.load) ? Number(cpu.load[0]).toFixed(2) : '--';
        this._subtitle.text = `${data.hostname ?? ''} · 已运行 ${formatDuration(data.uptime)} · 负载 ${load}`;

        const frequency = isNumber(cpu.frequency_mhz) ? `${(cpu.frequency_mhz / 1000).toFixed(2)} GHz` : '--';
        this._setRow('cpu', cpu.percent, `${frequency} · ${formatTemperature(cpu.temperature)}`);
        if (gpu) {
            const vram = isNumber(gpu.memory_total) && gpu.memory_total > 0
                ? `${formatBytes(gpu.memory_used)} / ${formatBytes(gpu.memory_total)}`
                : '共享内存';
            this._setRow('gpu', gpu.percent, `${vram} · ${formatTemperature(gpu.temperature)}`);
        } else {
            this._setRow('gpu', null, '未检测到 GPU');
        }
        this._setRow('memory', memory.percent, `${formatBytes(memory.used)} / ${formatBytes(memory.total)}`);

        if (battery && battery.present) {
            this._rows.battery.row.visible = true;
            const charging = battery.status === 'Charging';
            const stateTxt = charging ? '充电中' : (battery.status === 'Discharging' ? '放电' : (battery.status === 'Full' ? '已充满' : 'AC供电'));
            const parts = [stateTxt];
            if (isNumber(battery.power_watts) && battery.power_watts >= 0.05)
                parts.push(`${battery.power_watts.toFixed(1)} W`);
            const eta = formatEtaShort(battery.time_remaining_sec);
            if (eta)
                parts.push(eta);
            else if (isNumber(battery.health_percent))
                parts.push(`健康 ${Math.round(battery.health_percent)}%`);
            this._setRow('battery', battery.percent, parts.join(' · '), !charging);
        } else {
            this._rows.battery.row.visible = false;
        }

        if (swap.total > 0)
            this._setRow('swap', swap.percent, `${formatBytes(swap.used)} / ${formatBytes(swap.total)}`);
        else
            this._setRow('swap', null, '未启用');
        this._rows.network.down.text = `↓ ${formatRate(network.rx_rate)}`;
        this._rows.network.up.text = `↑ ${formatRate(network.tx_rate)}`;
        this._rows.network.detail.text = network.interface ?? '';
    }

    _autostartFile() {
        return Gio.File.new_for_path(GLib.build_filenamev([GLib.get_user_config_dir(), 'autostart', DESKTOP_ID]));
    }

    _setAutostart(enabled) {
        const file = this._autostartFile();
        const entry = `[Desktop Entry]
Type=Application
Name=Zenith Monitor
Comment=Ubuntu real-time performance monitor
Exec=${this._resolveBinPath()} --background
Icon=io.github.zenithmonitor.ZenithMonitor
Terminal=false
X-GNOME-Autostart-enabled=true
`;
        try {
            if (enabled) {
                GLib.mkdir_with_parents(file.get_parent().get_path(), 0o755);
                file.replace_contents(new TextEncoder().encode(entry), null, false,
                    Gio.FileCreateFlags.REPLACE_DESTINATION, null);
            } else if (file.query_exists(null)) {
                file.delete(null);
            }
        } catch (error) {
            logError(error, 'Zenith Monitor could not change autostart');
            this._autostartItem.setToggleState(file.query_exists(null));
        }
    }

    _launchDashboard() {
        const bin = this._resolveBinPath();
        if (bin.startsWith('/')) {
            this._spawn(bin);
            return;
        }
        const app = Shell.AppSystem.get_default().lookup_app(DESKTOP_ID);
        if (app) {
            app.activate();
            return;
        }
        this._spawn(bin);
    }

    _quitApp() {
        this._spawn(`${this._resolveBinPath()} --quit`);
    }

    _spawn(command) {
        try {
            GLib.spawn_command_line_async(command);
        } catch (error) {
            logError(error, `Zenith Monitor could not run: ${command}`);
        }
    }
}
