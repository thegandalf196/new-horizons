"""GTK4 desktop entry for player releases, updates, asset selection and startup status."""
# SPDX-License-Identifier: GPL-2.0-or-later

import os
import sys
from pathlib import Path
import threading
import time

import gi
gi.require_version('Gtk', '4.0')
from gi.repository import Gio, GLib, Gtk

import PortableLauncherLog as launcher_log
import PortableReleaseLauncher as release
import PortableReleaseNotes as release_notes
from PortableLauncherProcess import StartupCancellation, run_process
from PortableReleaseUpdate import version_key, version_label


def beta_name(version):
    """A suffixed beta names itself (0.94.0 Beta 3); an older unsuffixed one is 'Beta 0.93.1'."""
    label = version_label(version)
    return label if label != version else 'Beta ' + version


READY = 'NH_LAUNCHER_READY_V1'
# The project's permanent Discord invite; opened only as this fixed https address.
DISCORD = 'https://discord.gg/SqYw5DEvsf'
PREPARING = 'NH_LAUNCHER_PREPARING_ART_V1'
CODE = Path(__file__).absolute().parent
# The game's own freely licensed serif (SIL Open Font License), shipped in every package.
FONTS = ('Mods/vcmi/Content/Data/NotoSerif-Medium.ttf', 'Mods/vcmi/Content/Data/NotoSerif-Bold.ttf')
SERIF = 'Noto Serif'
WIDTH, BANNER_HEIGHT = 720, 352
TONES = ('ready', 'busy', 'offer', 'error')
# The Windows launcher draws the same palette (NHLookColors in Setup-Progress.ps1).
STYLE = b'''
window { background: #120e0a; color: #efe3c4; font-family: "Noto Serif", serif; font-size: 14px; }
.frame { border: 1px solid #8c7446; box-shadow: inset 0 0 0 3px #120e0a, inset 0 0 0 4px rgba(140, 116, 70, 0.45); }
.status { color: #efe3c4; font-size: 17px; text-shadow: 0 1px 3px #000000; }
.version { color: #cbb98e; text-shadow: 0 1px 3px #000000; }
.beta { color: #9fc6d6; }
.dot { font-size: 15px; text-shadow: 0 0 4px rgba(0, 0, 0, 0.8); }
.ready { color: #7fb24a; }
.busy { color: #d9a441; }
.offer { color: #e3c060; }
.error { color: #d0614a; }
.panel { background-image: linear-gradient(to bottom, #221a12, #17120c); border: 1px solid #8c7446;
         border-radius: 5px; box-shadow: inset 0 0 0 2px #17120c, inset 0 0 0 3px rgba(140, 116, 70, 0.35); }
.section { color: #d8b867; font-size: 13px; letter-spacing: 2px; }
.divider { background: rgba(140, 116, 70, 0.55); min-width: 1px; }
button { background-image: linear-gradient(to bottom, #3b2f22, #2a2118); color: #f0e3c3; border: 1px solid #a8884f;
         border-radius: 3px; padding: 7px 13px; box-shadow: none; }
button:hover { background-image: linear-gradient(to bottom, #4c3d2b, #352a1d); }
button:disabled { background-image: none; background: #1e1811; color: #7d7466; border-color: #4f4536; }
button:focus-visible { outline: 2px solid #f6e2a6; outline-offset: 1px; }
.play { background: #c8973f; background-image: linear-gradient(to bottom, #f3d58a, #d9ad57 46%, #b5832f 54%, #d3a650);
        color: #2a1a08; border: 1px solid #f6e2a6; border-radius: 4px; padding: 10px 18px;
        box-shadow: inset 0 0 0 1px rgba(90, 58, 12, 0.85), 0 0 0 1px #4a3618, 0 2px 8px rgba(0, 0, 0, 0.7); }
.play:hover { background-image: linear-gradient(to bottom, #fae3a3, #e6bd68 46%, #c2903a 54%, #dfb35d); }
.play:disabled { background-image: linear-gradient(to bottom, #6f6352, #574c3e); color: #2f2a23; border-color: #6d604c; }
.play label { font-size: 28px; font-weight: bold; letter-spacing: 2px; }
.play .play-icon { font-size: 22px; }
button.link { background: none; background-image: none; border: none; color: #e6d3a3; padding: 2px 3px; font-size: 13px; }
button.link label { text-decoration-line: underline; text-decoration-color: #8c7446; }
button.link:hover { color: #fff0c8; }
button.link:disabled { color: #6f6656; }
.muted { color: #6f5d3c; }
popover > contents { background: #1c1610; color: #efe3c4; border: 1px solid #8c7446; }
popover listview, popover row { background: transparent; color: #efe3c4; }
popover row:hover, popover row:selected { background: #463826; }
progressbar trough { background: #342b21; min-height: 6px; }
progressbar progress { background: #c6a357; min-height: 6px; }
textview, textview text { background: #1c1610; color: #efe3c4; }
'''


def load_fonts(code=CODE):
    """Make the packaged serif available to this process; the system serif remains the fallback."""
    try:
        gi.require_version('PangoCairo', '1.0')
        from gi.repository import PangoCairo
        fonts = PangoCairo.FontMap.get_default()
        for name in FONTS:
            path = code / name
            if path.is_file():
                fonts.add_font_file(str(path))
    except Exception as error:
        launcher_log.write(f'Packaged font not loaded: {launcher_log.describe_error(error)}')


class StatusLine:
    """The status text and its coloured dot. Text and tone change separately."""
    def __init__(self, label, dot):
        self.label, self.dot = label, dot
        self.mark('ready')

    def set_text(self, text):
        self.label.set_text(text)

    def get_text(self):
        return self.label.get_text()

    def mark(self, tone):
        for name in TONES:
            self.dot.remove_css_class(name)
        self.dot.add_css_class(tone if tone in TONES else 'ready')


class LauncherWindow(Gtk.ApplicationWindow):
    def __init__(self, application, original, package):
        super().__init__(application=application, title='New Horizons')
        self.open_track(original)
        self.offer, self.busy, self.closed = None, False, False
        # Play selected during an update check stops the check, then starts the game.
        self.play_after, self.started = False, time.monotonic()
        launcher_log.write(f'GTK {Gtk.get_major_version()}.{Gtk.get_minor_version()}.{Gtk.get_micro_version()}')
        # Notes from this session's last successful check of each track.
        self.fetched = {'stable': None, 'beta': None}
        self.kind, self.cancel, self.ready = '', threading.Event(), threading.Event()
        self.game_cancel = StartupCancellation()
        self.set_default_size(WIDTH, -1)
        self.set_resizable(False)
        self.connect('close-request', self.close_requested)
        load_fonts()
        css = Gtk.CssProvider()
        css.load_from_data(STYLE)
        Gtk.StyleContext.add_provider_for_display(self.get_display(), css, Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION)
        frame = Gtk.Box(orientation=Gtk.Orientation.VERTICAL)
        frame.add_css_class('frame')
        for side in ('top', 'bottom', 'start', 'end'):
            getattr(frame, 'set_margin_' + side)(6)
        self.set_child(frame)
        path = release.launcher_banner(CODE, self.installed_version(self.channel))
        frame.append(self.banner_view(path))
        frame.append(self.controls())
        self.refresh_version()
        self.set_busy(False)
        self.play.grab_focus()
        if release.automatic_checks(self.channel):
            GLib.idle_add(self.check_clicked, None)

    def banner_view(self, path):
        """The untitled release artwork with the title and the status drawn over its dark left side."""
        height = BANNER_HEIGHT
        try:  # On a small screen the artwork is cropped so the controls stay visible.
            monitor = self.get_display().get_monitors().get_item(0)
            height = max(200, min(BANNER_HEIGHT, monitor.get_geometry().height - 340))
        except Exception:
            pass
        # One drawing area paints the artwork cropped to fill it, the shading and the title,
        # so a small screen gets a lower banner rather than the artwork's own height.
        self.artwork = None
        self.art = Gtk.DrawingArea(hexpand=True, can_target=False, accessible_role=Gtk.AccessibleRole.IMG)
        self.art.set_content_height(height)
        self.art.update_property([Gtk.AccessibleProperty.LABEL], ['New Horizons release artwork'])
        self.art.set_draw_func(self.draw_banner)
        self.show_banner(path)
        overlay = Gtk.Overlay()
        overlay.set_child(self.art)
        status = self.status_column()
        status.set_halign(Gtk.Align.START)
        status.set_valign(Gtk.Align.END)
        overlay.add_overlay(status)
        return overlay

    def status_column(self):
        column = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=4)
        for side, value in (('top', 10), ('bottom', 18), ('start', 30), ('end', 22)):
            getattr(column, 'set_margin_' + side)(value)
        row = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=9)
        dot = Gtk.Label(label='●', valign=Gtk.Align.START)
        dot.add_css_class('dot')
        dot.set_accessible_role(Gtk.AccessibleRole.PRESENTATION)
        label = Gtk.Label(label='Ready to play.', xalign=0, wrap=True, max_width_chars=40)
        label.add_css_class('status')
        row.append(dot)
        row.append(label)
        column.append(row)
        self.status = StatusLine(label, dot)
        self.version_label = Gtk.Label(xalign=0, margin_start=24)
        self.version_label.add_css_class('version')
        column.append(self.version_label)
        working = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=10, margin_start=24, margin_top=4)
        self.progress = Gtk.ProgressBar(visible=False, valign=Gtk.Align.CENTER)
        self.progress.set_size_request(220, -1)
        working.append(self.progress)
        self.cancel_button = Gtk.Button(label='Cancel operation', visible=False)
        self.cancel_button.connect('clicked', self.cancel_clicked)
        working.append(self.cancel_button)
        column.append(working)
        return column

    def controls(self):
        panel = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL)
        panel.add_css_class('panel')
        for side, value in (('top', 10), ('bottom', 12), ('start', 12), ('end', 12)):
            getattr(panel, 'set_margin_' + side)(value)
        left = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=10, hexpand=True, homogeneous=False)
        for side, value in (('top', 18), ('bottom', 14), ('start', 20), ('end', 20)):
            getattr(left, 'set_margin_' + side)(value)
        self.play = Gtk.Button()
        self.play.add_css_class('play')
        face = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=14, halign=Gtk.Align.CENTER)
        icon = Gtk.Label(label='▶')
        icon.add_css_class('play-icon')
        icon.set_accessible_role(Gtk.AccessibleRole.PRESENTATION)
        face.append(icon)
        face.append(Gtk.Label(label='PLAY'))
        self.play.set_child(face)
        self.play.update_property([Gtk.AccessibleProperty.LABEL], ['Play'])
        self.play.connect('clicked', self.play_clicked)
        left.append(self.play)
        links = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=1, halign=Gtk.Align.CENTER)
        self.notes = self.link(links, "What's new", self.notes_clicked)
        self.separator(links)
        self.assets = self.link(links, 'Original game files', self.assets_clicked)
        self.separator(links)
        self.discord = self.link(links, 'Discord', self.discord_clicked)
        self.discord.set_tooltip_text('Join the New Horizons Discord server in your browser')
        left.append(links)
        panel.append(left)
        divider = Gtk.Box(margin_top=16, margin_bottom=16)
        divider.add_css_class('divider')
        panel.append(divider)
        right = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=10, hexpand=True)
        for side, value in (('top', 16), ('bottom', 16), ('start', 20), ('end', 20)):
            getattr(right, 'set_margin_' + side)(value)
        heading = Gtk.Label(label='VERSION TRACK', xalign=0)
        heading.add_css_class('section')
        right.append(heading)
        self.track = Gtk.DropDown.new_from_strings(['Stable', 'Beta (experimental, separate saves)'])
        self.track.set_selected(1 if self.channel == 'beta' else 0)
        self.track.update_property([Gtk.AccessibleProperty.LABEL], ['Version track'])
        self.track.connect('notify::selected', self.track_changed)
        right.append(self.track)
        actions = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=10, homogeneous=True, margin_top=6)
        self.check = Gtk.Button(label='Check for updates')
        self.check.connect('clicked', self.check_clicked)
        actions.append(self.check)
        self.install = Gtk.Button(label='Install update')
        self.install.connect('clicked', self.install_clicked)
        actions.append(self.install)
        right.append(actions)
        panel.append(right)
        return panel

    def separator(self, box):
        bar = Gtk.Label(label='|')
        bar.add_css_class('muted')
        bar.set_accessible_role(Gtk.AccessibleRole.PRESENTATION)
        box.append(bar)

    def link(self, box, label, callback):
        button = Gtk.Button(label=label)
        button.add_css_class('link')
        button.connect('clicked', callback)
        box.append(button)
        return button

    def show_banner(self, path):
        """Show verified artwork; a file that does not decode keeps the artwork shown."""
        if path is None:
            return False
        try:
            import cairo
            gi.require_version('Gdk', '4.0')
            from gi.repository import Gdk
            # GDK decodes the file; cairo's ARGB32 is premultiplied BGRA in memory on little-endian machines.
            downloader = Gdk.TextureDownloader.new(Gdk.Texture.new_from_filename(str(path)))
            downloader.set_format(Gdk.MemoryFormat.B8G8R8A8_PREMULTIPLIED if sys.byteorder == 'little'
                                  else Gdk.MemoryFormat.A8R8G8B8_PREMULTIPLIED)
            data, stride = downloader.download_bytes()
            width, height = downloader.get_texture().get_width(), downloader.get_texture().get_height()
            self.artwork = cairo.ImageSurface.create_for_data(bytearray(data.get_data()), cairo.FORMAT_ARGB32,
                                                              width, height, stride)
            self.art.queue_draw()
            launcher_log.write(f'Banner {path.name}')
        except Exception as error:
            launcher_log.write(f'Banner {path.name} not shown: {launcher_log.describe_error(error)}')
        return False

    def refresh_banner(self):
        """After an installation, the artwork the window would open with next time."""
        newest = release.newest_package(CODE, self.packages.values())
        self.show_banner(release.launcher_banner(newest, self.installed_version(self.channel)))

    def fetch_banner(self, banner):
        """A newer release's launcher banner, verified and cached in the background. Never waited for."""
        installed = self.installed_version(self.channel)
        if banner is None or installed is not None and version_key(banner['version']) <= version_key(installed):
            return
        def work():
            try:
                GLib.idle_add(self.show_banner, release.download_banner(banner))
            except Exception as error:
                launcher_log.write(f'Banner of {banner["version"]} not used: {launcher_log.describe_error(error)}')
        threading.Thread(target=work, daemon=True).start()

    def draw_banner(self, area, context, width, height):
        """The artwork cropped to fill the area, darkened behind the text, and the title in gold."""
        import cairo
        context.set_source_rgb(0.07, 0.055, 0.04)
        context.paint()
        if self.artwork is not None:
            scale = max(width / self.artwork.get_width(), height / self.artwork.get_height())
            context.save()
            context.translate((width - self.artwork.get_width() * scale) / 2,
                              (height - self.artwork.get_height() * scale) / 2)
            context.scale(scale, scale)
            context.set_source_surface(self.artwork, 0, 0)
            context.get_source().set_filter(cairo.FILTER_GOOD)
            context.paint()
            context.restore()
        shade = cairo.LinearGradient(0, height * 0.55, 0, height)
        shade.add_color_stop_rgba(0, 0.05, 0.04, 0.03, 0)
        shade.add_color_stop_rgba(1, 0.05, 0.04, 0.03, 0.75)
        context.set_source(shade)
        context.paint()
        side = cairo.LinearGradient(0, 0, width, 0)
        for stop, alpha in ((0, 0.86), (0.30, 0.62), (0.52, 0.18), (0.66, 0)):
            side.add_color_stop_rgba(stop, 0.04, 0.03, 0.02, alpha)
        context.set_source(side)
        context.paint()
        gi.require_version('Pango', '1.0')
        gi.require_version('PangoCairo', '1.0')
        from gi.repository import Pango, PangoCairo
        layout = PangoCairo.create_layout(context)
        font = Pango.FontDescription.from_string(SERIF + ' Bold')
        font.set_absolute_size(min(46, width / 15.5) * Pango.SCALE)
        layout.set_font_description(font)
        attributes = Pango.AttrList()
        attributes.insert(Pango.attr_letter_spacing_new(int(1.5 * Pango.SCALE)))
        layout.set_attributes(attributes)
        layout.set_text('NEW HORIZONS', -1)
        ink, logical = layout.get_pixel_extents()
        x, y = 30, round(height * 0.16)
        context.move_to(x + 2, y + 3)
        PangoCairo.layout_path(context, layout)
        context.set_source_rgba(0, 0, 0, 0.65)
        context.fill()
        context.move_to(x, y)
        PangoCairo.layout_path(context, layout)
        gold = cairo.LinearGradient(0, y + ink.y, 0, y + ink.y + ink.height)
        for stop, (r, g, b) in ((0, (255, 241, 176)), (0.45, (240, 196, 92)), (0.55, (214, 156, 52)), (1, (150, 88, 22))):
            gold.add_color_stop_rgb(stop, r / 255, g / 255, b / 255)
        context.set_source(gold)
        context.fill_preserve()
        context.set_source_rgba(0.15, 0.08, 0.02, 0.9)
        context.set_line_width(1.2)
        context.stroke()
        # A thin gold rule with a diamond under the title.
        rule, left, right = y + ink.y + ink.height + 14, x, x + logical.width
        line = cairo.LinearGradient(left, 0, right, 0)
        for stop, alpha in ((0, 0), (0.15, 0.85), (0.85, 0.85), (1, 0)):
            line.add_color_stop_rgba(stop, 0.80, 0.66, 0.38, alpha)
        context.set_source(line)
        context.set_line_width(1)
        context.move_to(left, rule + 0.5)
        context.line_to(right, rule + 0.5)
        context.stroke()
        middle = round((left + right) / 2) + 0.5
        context.move_to(middle, rule - 4.5)
        for dx, dy in ((5, 5), (0, 10), (-5, 5)):
            context.line_to(middle + dx, rule - 4.5 + dy)
        context.close_path()
        context.set_source_rgb(0.08, 0.06, 0.04)
        context.fill_preserve()
        context.set_source_rgba(0.85, 0.71, 0.42, 1)
        context.stroke()

    def open_track(self, original):
        """Open on the track the player last started the game on, when this installation
        has it, else on the track the installation was published on."""
        self.original = original
        self.packages = {track: release.choose_runtime(original, track) for track in ('stable', 'beta')}
        self.channel = release.opening_track(original, self.packages)
        self.package = self.packages[self.channel]

    def refresh_version(self):
        package = self.packages[self.channel]
        if self.channel == 'stable':
            self.version_label.set_text('Installed version ' + version_label(release.version_text(package)) if package
                                        else 'No stable version installed yet. Check for updates to find one.')
            self.version_label.remove_css_class('beta')
            return
        self.version_label.add_css_class('beta')
        self.version_label.set_text(beta_name(release.version_text(package)) + ' · separate saves'
                                    if package else 'No beta installed yet. Check for updates to find one.')

    def track_changed(self, dropdown, parameter):
        if self.busy:
            dropdown.set_selected(0 if self.channel == 'stable' else 1)
            return
        self.channel = 'beta' if dropdown.get_selected() == 1 else 'stable'
        self.package, self.offer = self.packages[self.channel], None
        self.refresh_version()
        self.set_busy(False)
        self.status.mark('ready')
        self.status.set_text('Beta builds try experimental changes and keep their own saves and settings.'
                             if self.channel == 'beta' else 'Ready to play.')
        if self.package is None:  # An empty track looks for its first release.
            self.check_clicked(None)

    def set_busy(self, busy):
        self.busy = busy
        for button in (self.check, self.assets, self.notes):
            button.set_sensitive(not busy)
        # Play stays available during an update check; selecting it stops the check.
        self.play.set_sensitive((not busy or self.kind in ('check', 'notes')) and not self.play_after
                                and self.package is not None)
        self.track.set_sensitive(not busy)
        self.install.set_sensitive(not busy and self.offer is not None)
        self.cancel_button.set_visible(busy and self.kind in ('game', 'install', 'assets')
                                       and not (self.kind == 'game' and self.ready.is_set()))
        self.progress.set_visible(busy)
        if busy:
            self.progress.pulse()

    def begin(self, kind, operation, finished):
        if self.busy:
            return
        self.kind = kind
        self.cancel.clear()
        self.started = time.monotonic()
        launcher_log.write(f'Started {kind} on the {self.channel} track')
        self.set_busy(True)
        self.status.mark('busy')
        self.get_application().hold()
        def work():
            try:
                result, error = operation(), None
            except Exception as caught:
                result, error = None, caught
            GLib.idle_add(self.complete, result, error, finished)
        threading.Thread(target=work, daemon=True).start()

    def complete(self, result, error, finished):
        self.set_busy(False)
        play, self.play_after = self.play_after, False
        elapsed = int((time.monotonic() - self.started) * 1000)
        self.status.mark('ready')
        try:
            if play:
                launcher_log.write(f'Stopped {self.kind} after {elapsed} ms to start the game')
            elif error:
                launcher_log.write(f'{self.kind} failed after {elapsed} ms: {launcher_log.describe_error(error)}')
                self.status.mark('error')
                self.status.set_text(str(error) + launcher_log.hint())
            else:
                launcher_log.write(f'{self.kind} finished after {elapsed} ms')
                finished(result)
        except Exception as caught:
            launcher_log.write(f'{self.kind} result failed: {launcher_log.describe_error(caught)}')
            self.status.mark('error')
            self.status.set_text(str(caught) + launcher_log.hint())
        if not self.busy:
            # The handler may have changed the package or offer the buttons depend on.
            self.set_busy(False)
        application = self.get_application()
        application.release()
        if self.closed:
            application.quit()
        elif play:
            self.play_clicked(None)
        return False

    def status_changed(self, text):
        GLib.idle_add(self.status.set_text, text)

    def check_clicked(self, button):
        if self.busy:
            return False
        channel = self.channel
        self.status.set_text('Checking for a beta release…' if channel == 'beta' else 'Checking the official release…')
        operation = self.track_check(channel)
        self.begin('check', operation, lambda result: self.checked(channel, *result))
        return False

    def track_check(self, channel):
        baseline, installed = release.track_baseline(self.original, channel), self.installed_version(channel)
        return lambda: release.check_release_notes_bounded(baseline, installed, self.cancel, channel)

    def installed_version(self, channel):
        package = self.packages[channel]
        return release.version_text(package) if package else None

    def checked(self, channel, offer, notes, banner=None):
        if channel != self.channel:
            return
        self.offer = offer
        self.fetched[channel] = {**(self.fetched[channel] or {}), **notes}
        self.install.set_sensitive(offer is not None)
        if offer:
            name = beta_name(offer['version']) if channel == 'beta' else 'Version ' + version_label(offer['version'])
            self.status.mark('offer')
            self.status.set_text(name + ' is available.')
            self.fetch_banner(banner)
        elif channel == 'beta':
            self.status.set_text('No beta newer than your installed versions is available right now.')
        elif self.package is None:
            self.status.set_text('No stable release is available right now.')
        else:
            self.status.set_text('You have the latest version.')

    def notes_clicked(self, button):
        """Show this track's notes, checking once per session; offline shows the bundled notes."""
        if self.busy:
            return
        channel = self.channel
        if self.fetched[channel] is not None:
            self.show_notes(channel)
            return
        check = self.track_check(channel)
        def operation():
            try:
                return check(), None
            except Exception as error:
                return None, error
        def finished(result):
            if channel != self.channel:
                return
            if result[0] is not None:
                self.checked(channel, *result[0])
            else:
                self.status.set_text('Could not reach the release server. Showing the notes included with this version.')
            self.show_notes(channel)
        self.status.set_text('Loading release notes…')
        self.begin('notes', operation, finished)

    def show_notes(self, channel):
        installed = self.installed_version(channel)
        text = release_notes.compose(channel, installed, self.offer['version'] if self.offer else None,
                                     self.fetched[channel], release_notes.bundled(self.packages[channel], installed))
        NotesWindow(self, 'Beta' if channel == 'beta' else 'Stable', text).present()

    def update_progress(self, value):
        phase = value['phase']
        if phase == 'download':
            received, total = value.get('received', 0), value.get('total', 0)
            if isinstance(received, int) and isinstance(total, int) and 0 <= received <= total and total > 0:
                GLib.idle_add(self.progress.set_fraction, received / total)
                self.status_changed(f'Downloading update… {received // 1048576} / {total // 1048576} MB')
        else:
            self.status_changed({'check': 'Verifying the official release…', 'extract': 'Extracting update…',
                                 'verify': 'Verifying package files…', 'probe': 'Checking the updated game…'}.get(phase, 'Preparing update…'))

    def install_clicked(self, button):
        if self.offer is None or self.busy:
            return
        self.status.set_text('Preparing the selected update…')
        channel = self.offer.get('channel', 'stable')
        def installed(package):
            self.packages[channel] = package
            if channel == self.channel:
                self.package = package
            self.offer = None
            self.refresh_version()
            self.refresh_banner()
            self.status.set_text('Update installed. Ready to play.')
        self.begin('install', lambda: release.install_release(self.original, self.offer, self.update_progress, self.cancel), installed)

    def assets_clicked(self, button):
        self.status.set_text('Choose your original Heroes III Complete folder…')
        def selected(result):
            if result.returncode:
                raise RuntimeError(result.stderr[-1500:] or 'Original game file selection failed')
            self.status.set_text('Original game file selection completed.')
        package, channel = self.package or self.packages['stable'] or self.packages['beta'], self.channel
        self.begin('assets', lambda: run_process(release.setup_command(package, ('--select-assets', '--setup-only'), channel),
                                               cancel=self.cancel), selected)

    def discord_clicked(self, button):
        """The Discord invite in the default browser, through GTK's portal-aware launcher."""
        try:
            Gtk.UriLauncher.new(DISCORD).launch(self, None, self.discord_opened)
        except Exception as error:
            self.discord_failed(error)

    def discord_opened(self, launcher, result):
        try:
            launcher.launch_finish(result)
            launcher_log.write('Discord invite opened')
        except Exception as error:
            self.discord_failed(error)

    def discord_failed(self, error):
        launcher_log.write(f'Could not open the Discord invite: {launcher_log.describe_error(error)}')
        self.status.set_text('Could not open your browser. The Discord invite is ' + DISCORD)

    def play_clicked(self, button):
        if self.package is None:
            return
        if self.busy:
            if self.kind in ('check', 'notes') and not self.play_after:
                launcher_log.write('Play selected during the update check; stopping the check')
                self.play_after = True
                self.play.set_sensitive(False)
                self.status.set_text('Stopping the update check and starting New Horizons…')
                self.cancel.set()
            return
        package, channel = self.package, self.channel
        # Only starting the game is remembered; choosing a track without playing is not.
        release.remember_track(channel)
        self.game_cancel = StartupCancellation()
        self.ready = self.game_cancel.ready
        launcher_log.write(f'Game starts from {package} on the {channel} track')
        self.status.set_text('Checking original game files…')
        environment = dict(os.environ)
        environment.pop('NH_PORTABLE_UPDATE_REQUEST', None)
        environment.pop(launcher_log.ENVIRONMENT, None)
        environment['NH_LAUNCHER_STATUS'] = '1'
        environment['NH_LAUNCHER_MANAGES_UPDATES'] = '1'
        def output(line):
            if line == PREPARING:
                self.status_changed('Preparing artwork and starting the game…')
            elif line == READY:
                self.game_cancel.mark_ready()
                GLib.idle_add(self.cancel_button.set_visible, False)
                self.status_changed('Game running.')
        def finished(result):
            launcher_log.write(f'Game exited with code {result.returncode}')
            if result.returncode:
                self.status.mark('error')
                self.status.set_text('Game exited with code ' + str(result.returncode) + '.\n' + result.stderr[-1000:])
            else:
                self.status.set_text('Game closed.' if self.ready.is_set() else 'Launch cancelled before the game opened.')
        self.begin('game', lambda: run_process(release.setup_command(package, channel=channel), environment,
                                             on_stdout=output, cancel=self.game_cancel), finished)

    def cancel_clicked(self, button):
        if self.kind == 'game':
            self.game_cancel.set()
        else:
            self.cancel.set()

    def close_requested(self, window):
        if self.busy:
            self.closed = True
            if self.kind != 'game' or not self.ready.is_set():
                self.cancel_clicked(None)
            self.set_visible(False)
            return True
        return False


class NotesWindow(Gtk.Window):
    """Read-only plain text: the buffer never interprets markup or links."""
    def __init__(self, parent, track, text):
        super().__init__(title="What's new · " + track, transient_for=parent, modal=True)
        self.set_default_size(560, 460)
        panel = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=12)
        for side in ('top', 'bottom', 'start', 'end'):
            getattr(panel, 'set_margin_' + side)(16)
        self.set_child(panel)
        view = Gtk.TextView(editable=False, cursor_visible=False, wrap_mode=Gtk.WrapMode.WORD_CHAR)
        for side in ('top', 'bottom', 'left', 'right'):
            getattr(view, 'set_' + side + '_margin')(8)
        view.get_buffer().set_text(text)
        scroller = Gtk.ScrolledWindow(vexpand=True, hscrollbar_policy=Gtk.PolicyType.NEVER)
        scroller.set_child(view)
        panel.append(scroller)
        close = Gtk.Button(label='Close', halign=Gtk.Align.END)
        close.connect('clicked', lambda button: self.close())
        panel.append(close)
        self.set_default_widget(close)
        keys = Gtk.ShortcutController()
        keys.add_shortcut(Gtk.Shortcut.new(Gtk.ShortcutTrigger.parse_string('Escape'),
                                           Gtk.NamedAction.new('window.close')))
        self.add_controller(keys)


def run_window(original, package):
    application = Gtk.Application(application_id='org.newhorizons.PlayerLauncher', flags=Gio.ApplicationFlags.NON_UNIQUE)
    application.connect('activate', lambda app: LauncherWindow(app, original, package).present())
    return application.run([])
