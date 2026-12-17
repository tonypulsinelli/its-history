"""ith_chr_portraits -- render PNG portraits of our MetaHuman cast assets
(/Game/ItsHistory/Characters/MetaHumans/Cast) so the Characters studio can see
faces, outfits and aging without a person at the PC (cards CHR-02, CHR-06,
It's History, a game by Apoth/TP).

*** UNTESTED IN UE until the PC runner logs a pass. Needs the FULL editor
*** with rendering (runner step run_script_editor), and the editor must stay
*** open while it works: it runs across editor ticks and quits the editor
*** itself when done (or after ITH_PORTRAIT_TIMEOUT seconds, default 900).

One person per editor session by default (ITH_PORTRAITS_PER_RUN): a person
whose four PNGs already exist is skipped, so re-run until left=0. Each opening
counts as a try in portraits_ledger.json (next to the PNGs); after
ITH_PORTRAIT_TRIES tries (default 3) a person is given up (gaveup=N), so one
who always fails can't block the rest. Skinned asset and texture compiles are
limited to one at a time, nobody new is opened at ITH_PORTRAIT_RAM_STOP% RAM
(default 62), and the job stops (editor quits) if RAM reaches
ITH_PORTRAIT_RAM_KILL% (default 72) while a person compiles or shoots (with
ITH_PORTRAIT_NO_QUIT=1 it stops but the editor stays open).
ITH_PORTRAIT_BAKE=1 also saves the preview's transient meshes under
/Game/ItsHistory/Characters/Baked/<person> and lists every part (probe for
showing the cast in game; see bake_parts).
A RAM stop is counted apart (portraits_ramstops.json, give up after
ITH_PORTRAIT_RAM_STOPS, default 4) and sends the person behind untried ones;
delete both ledgers to retry people who were given up. ITH_PORTRAIT_LOWMEM=1 (default) turns off Lumen,
reflections and virtual shadows for the session, caps the texture pool and
shoots at 0.75 size (with ITH_PORTRAIT_NO_QUIT=1 those settings stay on in
the open editor).
For each asset (ITH_PORTRAITS, ';'-separated names, else the default list):
  1. adds the character for editing and spawn_meta_human_actor puts the
     preview actor in the level (up to 6 tries, 30 ticks apart). The MetaHuman
     asset editor (heavy: its own preview world) is opened only if that fails
     (ITH_PORTRAIT_EDITOR_FALLBACK=1, default) or always with
     ITH_PORTRAIT_EDITOR=1; then it waits 60 ticks and tries 6 more times;
  2. waits ITH_PORTRAIT_SETTLE ticks (default 240), at least
     ITH_PORTRAIT_SETTLE_MIN_S seconds (20), and until no skinned mesh is
     compiling (up to ITH_PORTRAIT_SETTLE_MAX_S, 300 s; 120 s when this build
     can't tell), so meshes, grooms and textures are in;
     (shots: each waits until its AutomationEditorTask reports done)
  3. takes four high-res shots with a camera actor framed on the person's
     parts near the rig (person_box; the actor's own bounds reach the origin): full body and face, from two sides 90 degrees apart (we don't
     know yet which way the preview actor faces);
  4. removes the preview actor itself (it lives in the level), closes the
     asset editor if open, and only
     then releases the character from editing if the script added it.
Lighting: the open world's own sun, or (if it has none) a sun, sky atmosphere
and real-time sky light that the script adds. It never creates, loads or saves
a level (a level switch crashes this editor), works ITH_PORTRAIT_Z cm (default
100000) above the open world's origin, and removes what it spawned. Run the
editor with -unattended on a /Game map (it waits until one is open, since
nothing can be spawned into /Engine/Maps/Entry); the map is never saved. PNGs go to $ITH_RUNNER_OUT/Characters/portraits (else
Game/Saved/ITH/Characters/portraits). Report portraits.json; last line:
ITH_CHR_PORTRAITS=<shots written>/<shots planned> left=<people> gaveup=<people> <report path>.
"""
from __future__ import annotations

import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import ith_chr_common as C  # noqa: E402

unreal = C.unreal
DEFAULT = ["MHC_ITH_Edie_8", "MHC_ITH_Edie_72", "MHC_ITH_Lena_8", "MHC_ITH_Lena_72",
           "MHC_ITH_Ivo_8", "MHC_ITH_Ivo_72", "MHC_ITH_Otis_8", "MHC_ITH_Otis_72",
           "MHC_ITH_Cleo_45", "MHC_ITH_Dev_45"]
SHOTS = [("body", 0.0), ("face", 0.0), ("body", 90.0), ("face", 90.0)]
OPEN_WAIT = 60      # ticks after opening the MetaHuman editor before spawning
SPAWN_TRIES = 6     # spawn attempts, 30 ticks apart
RIG_Z = int(os.environ.get("ITH_PORTRAIT_Z", "100000"))   # cm above the open world's origin
FOV = 30.0
MAX_TRIES = 3       # failed sessions per person before giving up (ITH_PORTRAIT_TRIES)
MAX_RAM_STOPS = 4   # RAM stops per person before giving up (ITH_PORTRAIT_RAM_STOPS)
RAM_CHECK_TICKS = 30


def portrait_names(env_value):
    if not env_value:
        return list(DEFAULT)
    out = []
    for part in env_value.replace("\n", ";").split(";"):
        p = part.strip()
        if p and p not in out:
            out.append(p)
    return out


def frame(origin, extent, kind, yaw_deg, fov_deg=FOV, aspect=1.0):
    """Camera (location, (pitch, yaw, roll)) looking at a standing person whose
    bounds are origin/extent (x, y, z; cm). 'body' fits the whole height,
    'face' the top 16% (head). The camera sits on the +X side rotated by
    yaw_deg about the person, at eye level of the target, looking back.
    fov_deg is UE's horizontal field of view; aspect = image height / width,
    so the vertical half-angle is atan(tan(h/2) * aspect). Returns the
    rotation as (pitch, yaw, roll)."""
    import math
    ox, oy, oz = origin
    ex, ey, ez = extent
    height = 2.0 * ez
    if kind == "face":
        tz = oz + ez - 0.09 * height     # mid-head
        span = 0.24 * height             # head plus a little shoulder
    else:
        tz = oz
        span = 1.12 * height
    tan_v = math.tan(math.radians(fov_deg) / 2.0) * float(aspect)
    dist = (span / 2.0) / tan_v
    yaw = math.radians(yaw_deg)
    loc = (ox + dist * math.cos(yaw), oy + dist * math.sin(yaw), tz)
    look_yaw = (yaw_deg + 180.0) % 360.0
    return loc, (0.0, look_yaw, 0.0)


def rotator(rot):
    """unreal.Rotator from (pitch, yaw, roll): its positional order is roll, pitch, yaw."""
    return unreal.Rotator(roll=rot[2], pitch=rot[0], yaw=rot[1])


def shot_size(kind, scale=1.0):
    w, h = (768, 768) if kind == "face" else (864, 1296)
    return int(w * scale) // 8 * 8, int(h * scale) // 8 * 8


# Applied when ITH_PORTRAIT_LOWMEM=1 (default): portraits don't need Lumen,
# virtual shadow maps or a big texture pool, and opening one MetaHuman already
# pushed Tony's PC past the runner's 80% cap (16 Dec, portraits7).
LOWMEM_CVARS = ("r.DynamicGlobalIlluminationMethod 0", "r.ReflectionMethod 0",
                "r.Shadow.Virtual.Enable 0", "r.Streaming.PoolSize 1500",
                "r.Streaming.LimitPoolSizeToVRAM 1")


def read_ledger(directory, path_fn=None):
    """name -> count, from portraits_ledger.json (tries) or, with
    path_fn=ram_path, portraits_ramstops.json; anything malformed is dropped."""
    doc = C.read_json((path_fn or ledger_path)(directory), {})
    out = {}
    if isinstance(doc, dict):
        for k, v in doc.items():
            try:
                n = int(v)
            except (TypeError, ValueError):
                continue
            if isinstance(k, str) and n > 0:
                out[k] = n
    return out


def shot_file(out_dir, asset, kind, yaw):
    return os.path.join(out_dir, "%s_%s_%03d.png" % (asset, kind, int(yaw)))


def shots_done(directory, name):
    return all(os.path.isfile(shot_file(directory, name, k, y)) for k, y in SHOTS)


def ledger_path(directory):
    return os.path.join(directory, "portraits_ledger.json")


def ram_path(directory):
    return os.path.join(directory, "portraits_ramstops.json")


def portrait_batch(names, directory, per_run, tries=None, max_tries=MAX_TRIES, ram_stops=None,
                   max_ram_stops=MAX_RAM_STOPS):
    """(this run, done, later, given up). A person is done when all their shots
    exist. Each opening counts as a try (tries: name -> count, from the ledger,
    written before the MetaHuman opens so a crash counts too); a RAM stop is
    counted apart (ram_stops) because a busy PC isn't the person's fault. A
    person is given up after max_tries tries or max_ram_stops RAM stops, so one
    who always fails can't block everyone after them. The queue is ordered by
    openings (tries, RAM stops included; stable), so people never tried go first. One MetaHuman
    per session keeps the PC under its RAM cap."""
    tries = tries or {}
    ram_stops = ram_stops or {}
    done, gave_up, pending = [], [], []
    for n in names:
        t = int(tries.get(n, 0))
        rs = int(ram_stops.get(n, 0))
        if shots_done(directory, n):
            done.append(n)
        elif t - rs >= max_tries or rs >= max_ram_stops:
            gave_up.append(n)
        else:
            pending.append((t, n))
    queue = [n for _, n in sorted(pending, key=lambda p: p[0])]
    return queue[:per_run], done, queue[per_run:], gave_up


def person_box(parts, rig_z, near=1000.0, max_half=400.0):
    """(origin, extent, used) around a person from component boxes
    [(name, (ox, oy, oz), (ex, ey, ez))]. The actor's own bounds spanned the
    world origin to the rig (PC, 16 Dec: some component stays at 0), so only
    person-sized boxes count, preferring those near the rig height."""
    sized = [p for p in parts if 0.5 < max(p[2]) <= max_half]
    close = [p for p in sized if abs(p[1][2] - rig_z) <= near]
    use = close or sized
    if not use:
        return None
    lo = [min(p[1][i] - p[2][i] for p in use) for i in range(3)]
    hi = [max(p[1][i] + p[2][i] for p in use) for i in range(3)]
    origin = tuple((lo[i] + hi[i]) / 2.0 for i in range(3))
    extent = tuple((hi[i] - lo[i]) / 2.0 for i in range(3))
    return origin, extent, [p[0] for p in use]


def actor_box(origin, extent, rig_z, max_half=400.0):
    """The actor's own bounds, cut to the person when they also reach a part
    left at the world origin (PC, 16 Dec: z 0..rig+height): keep the top and
    stand the person on the rig."""
    if extent[2] <= max_half:
        return origin, extent, ["actor"]
    top = origin[2] + extent[2]
    bottom = max(rig_z, top - 2.0 * max_half)
    half = max(1.0, (top - bottom) / 2.0)
    return ((origin[0], origin[1], bottom + half), (min(extent[0], 60.0), min(extent[1], 60.0), half),
            ["actor-cut"])


BAKE_ROOT = "/Game/ItsHistory/Characters/Baked"


def transient_path(path):
    """True for objects that live only in memory (the MetaHuman preview's meshes)."""
    return (not path) or path.startswith("/Engine/Transient") or "/Transient" in path.split(".")[0]


def out_dir():
    base = os.environ.get("ITH_RUNNER_OUT")
    d = os.path.join(base, "Characters", "portraits") if base else os.path.join(C.SAVED_DIR, "portraits")
    os.makedirs(d, exist_ok=True)
    return d


class Job:
    """State machine driven by the Slate post-tick callback."""

    def __init__(self, names, all_names=None):
        self.names = names
        self.all_names = list(all_names or names)
        self.dir = out_dir()
        self.max_tries = max(1, C.env_int("ITH_PORTRAIT_TRIES", str(MAX_TRIES)))
        self.max_ram_stops = max(1, C.env_int("ITH_PORTRAIT_RAM_STOPS", str(MAX_RAM_STOPS)))
        self.ram_stop = C.env_int("ITH_PORTRAIT_RAM_STOP", "62")
        self.ram_kill = C.env_int("ITH_PORTRAIT_RAM_KILL", "72")
        self.ram_ticks = 0
        self.ram_tripped = False
        self.use_editor = os.environ.get("ITH_PORTRAIT_EDITOR", "0") == "1"
        self.editor_open = False
        self.scale = 0.75 if os.environ.get("ITH_PORTRAIT_LOWMEM", "1") == "1" else 1.0
        self.results = []
        self.i = -1
        self.wait = 0
        self.phase = "setup"
        self.shot = 0
        self.actor = None
        self.character = None
        self.camera = None
        self.handle = None
        self.task = None
        self.task_ticks = 0
        self.finished = False
        self.spawned = []
        self.waiting_logged = False
        self.spawn_tries = 0
        self.added_by_us = False
        self.start = time.time()
        self.timeout = float(os.environ.get("ITH_PORTRAIT_TIMEOUT", "900"))
        self.settle = int(os.environ.get("ITH_PORTRAIT_SETTLE", "240"))
        self.in_tick = False
        self.bake = os.environ.get("ITH_PORTRAIT_BAKE") == "1"
        self.spawned_at = 0.0
        # Without the asset editor nobody waits for the meshes: on the PC (16 Dec)
        # the shots fired ~10 s after spawning, before the skinned meshes were
        # built, and showed an empty sky. Wait for them (seconds, not ticks).
        self.settle_min_s = float(os.environ.get("ITH_PORTRAIT_SETTLE_MIN_S", "20"))
        self.settle_max_s = float(os.environ.get("ITH_PORTRAIT_SETTLE_MAX_S", "300"))
        self.settle_blind_s = float(os.environ.get("ITH_PORTRAIT_SETTLE_BLIND_S", "120"))
        self.sub = unreal.get_editor_subsystem(unreal.MetaHumanCharacterEditorSubsystem)
        self.editors = unreal.get_editor_subsystem(unreal.AssetEditorSubsystem)
        self.actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    # -- setup -------------------------------------------------------------
    def setup(self):
        """Never creates, loads or saves a level: switching levels in this
        editor crashes ("World Memory Leaks", MassEntity keeps the old world;
        PC, 16 Dec). Works in whatever world is open, RIG_Z cm up and out of
        the way, adds a sun, sky and sky light only if the world has no
        directional light, and removes everything it spawned at the end."""
        world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
        C.log("portraits in the open world %s at z=%d (not saved)" %
              (world.get_path_name() if world else None, RIG_Z))
        have_sun = any(isinstance(a, unreal.DirectionalLight) for a in self.actors.get_all_level_actors())
        lights = [] if have_sun else [
            (unreal.DirectionalLight, (0, 0, RIG_Z + 500), (-35.0, -40.0, 0.0)),
            (unreal.SkyAtmosphere, (0, 0, 0), (0.0, 0.0, 0.0)),
            (unreal.SkyLight, (0, 0, RIG_Z + 300), (0.0, 0.0, 0.0))]
        for cls, loc, rot in lights:
            try:
                a = self.actors.spawn_actor_from_class(cls, unreal.Vector(*loc), rotator(rot))
                self.spawned.append(a)
                if cls is unreal.DirectionalLight:
                    comp = a.get_component_by_class(unreal.DirectionalLightComponent)
                    comp.set_editor_property("atmosphere_sun_light", True)
                    comp.set_editor_property("intensity", 8.0)
                if cls is unreal.SkyLight:
                    comp = a.get_component_by_class(unreal.SkyLightComponent)
                    comp.set_editor_property("real_time_capture", True)
            except Exception as exc:  # noqa: BLE001
                C.warn("light %s: %s" % (cls, exc))
        self.camera = self.actors.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(300, 0, RIG_Z + 100),
                                                         rotator((0.0, 180.0, 0.0)))
        if self.camera is None:
            C.warn("could not spawn a camera in %s" % world.get_path_name())
            return False
        self.spawned.append(self.camera)
        try:
            cc = self.camera.get_component_by_class(unreal.CameraComponent)
            cc.set_editor_property("field_of_view", FOV)
            cc.set_editor_property("constrain_aspect_ratio", False)
        except Exception as exc:  # noqa: BLE001
            C.warn("camera: %s" % exc)
        return True

    def remove_spawned(self):
        for a in self.spawned:
            try:
                self.actors.destroy_actor(a)
            except Exception:  # noqa: BLE001
                pass
        self.spawned = []

    # -- per character ----------------------------------------------------
    def open_next(self):
        self.close_current()
        self.i += 1
        if self.i >= len(self.names):
            return False
        load = C.memory_load()
        if load is not None and load >= self.ram_stop:
            C.warn("RAM at %d%%: %s left for the next run" % (load, ", ".join(self.names[self.i:])))
            return False
        name = self.names[self.i]
        r = {"asset": name, "shots": []}
        self.results.append(r)
        ledger = read_ledger(self.dir)
        ledger[name] = ledger.get(name, 0) + 1    # before opening: a crash counts as a try
        r["try"] = ledger[name]
        C.write_json(ledger_path(self.dir), ledger)
        path = "%s/%s" % (C.CAST_PATH, name)
        self.character = unreal.load_asset(path)
        if self.character is None:
            C.warn("%s: not found" % path)
            r["error"] = "not found"
            return self.open_next()
        self.actor = None
        self.spawn_tries = 0
        self.shot = 0
        self.editor_open = False
        if self.use_editor and not self.open_editor():
            return self.open_next()
        self.wait = OPEN_WAIT if self.editor_open else 10
        return True

    def open_editor(self):
        """The MetaHuman asset editor (its own preview world, lighting and
        viewport) costs a lot of RAM, so by default we only add the character
        for editing and spawn; the editor is the fallback when spawning fails.
        It opens over several ticks: spawning straight away returned None."""
        r = self.results[-1]
        try:
            self.editors.open_editor_for_assets(assets=[self.character])
        except Exception as exc:  # noqa: BLE001
            C.warn("%s: open editor: %s" % (r["asset"], exc))
            r["error"] = str(exc)
            return False
        self.editor_open = True
        r["assetEditor"] = True
        return True

    def try_spawn(self):
        """True when the preview actor is in the level; False to wait and retry."""
        r = self.results[-1]
        try:
            # "SpawnMetaHumanActor called with invalid character" (PC, 16 Dec): the
            # subsystem only knows characters added for editing, which opening the
            # asset editor may not have done yet. Add it ourselves if needed.
            if not self.sub.is_object_added_for_editing(self.character):
                if self.sub.try_add_object_to_edit(self.character):
                    self.added_by_us = True
                    r["addedForEditing"] = True
        except Exception as exc:  # noqa: BLE001
            C.warn("%s: add for editing: %s" % (r["asset"], exc))
        try:
            actor = self.sub.spawn_meta_human_actor(character=self.character)
        except Exception as exc:  # noqa: BLE001
            C.warn("%s: spawn: %s" % (r["asset"], exc))
            actor = None
        self.spawn_tries += 1
        if actor is None:
            return False
        self.actor = actor          # stored first, so close_current removes it even if the move fails
        r["spawnTries"] = self.spawn_tries
        try:
            actor.set_actor_location_and_rotation(unreal.Vector(0, 0, RIG_Z), rotator((0.0, 0.0, 0.0)), False, True)
        except Exception as exc:  # noqa: BLE001
            C.warn("%s: move to the rig: %s (shooting where it stands)" % (r["asset"], exc))
        return True

    def close_current(self):
        """Remove the spawned actor (it lives in the level), save, close the
        asset editor if open, and only then release the character from editing
        if we added it."""
        if self.actor is not None:
            try:  # spawn_meta_human_actor puts it in the level, not the editor's preview world: remove it ourselves
                self.actors.destroy_actor(self.actor)
            except Exception as exc:  # noqa: BLE001
                C.warn("remove preview actor: %s" % exc)
        if self.character is not None:
            try:  # our own cast asset: save it if the editor touched it, so quitting never prompts
                unreal.EditorAssetLibrary.save_loaded_asset(self.character, True)
            except Exception as exc:  # noqa: BLE001
                C.warn("save %s: %s" % (self.character.get_name(), exc))
            try:
                self.editors.close_all_editors_for_asset(self.character)
            except Exception as exc:  # noqa: BLE001
                C.warn("close editor: %s" % exc)
            if self.added_by_us:
                try:
                    if self.sub.is_object_added_for_editing(self.character):
                        self.sub.remove_object_to_edit(self.character)
                except Exception as exc:  # noqa: BLE001
                    C.warn("remove from editing: %s" % exc)
        self.added_by_us = False
        self.character = None
        self.actor = None
        try:
            unreal.SystemLibrary.collect_garbage()
        except Exception:  # noqa: BLE001
            pass

    def ram_over(self):
        """Checked every RAM_CHECK_TICKS ticks while a person compiles and shoots:
        at ITH_PORTRAIT_RAM_KILL% (default 72, under the runner's 80% kill) the job
        stops and the editor quits, which frees the memory."""
        self.ram_ticks += 1
        if self.ram_ticks < RAM_CHECK_TICKS:
            return False
        self.ram_ticks = 0
        load = C.memory_load()
        if load is not None and load >= self.ram_kill:
            C.warn("RAM at %d%% (stop at %d%%): stopping; this person is retried next run" % (load, self.ram_kill))
            self.ram_tripped = True
            if self.results:
                r = self.results[-1]
                r["error"] = "RAM %d%%" % load
                stops = read_ledger(self.dir, ram_path)   # the PC was busy: counted apart from tries
                stops[r["asset"]] = stops.get(r["asset"], 0) + 1
                C.write_json(ram_path(self.dir), stops)
            return True
        return False

    def take_shot_index(self, index):
        r = self.results[-1]
        kind, yaw = SHOTS[index]
        box = self.person_bounds()
        if box is None:
            C.warn("%s: no person-sized parts to frame" % r["asset"])
            return
        origin, extent, used = box
        r["framedOn"] = used
        w, h = shot_size(kind, self.scale)
        loc, rot = frame(origin, extent, kind, yaw, aspect=float(h) / w)
        self.camera.set_actor_location_and_rotation(unreal.Vector(*loc), rotator(rot), False, True)
        f = shot_file(self.dir, r["asset"], kind, yaw)
        self.task = None
        try:
            self.task = unreal.AutomationLibrary.take_high_res_screenshot(w, h, f, camera=self.camera)
            r["shots"].append(f)
        except Exception as exc:  # noqa: BLE001
            C.warn("%s %s: %s" % (r["asset"], kind, exc))
        r["bounds"] = [list(origin), list(extent)]

    def bake_parts(self):
        """ITH_PORTRAIT_BAKE=1 (probe for CHR-02 in game): save the preview
        actor's meshes (face, body, clothes; transient while the character is
        being edited) as real assets under BAKE_ROOT/<person>, so the game can
        show the edited face and outfit without Epic's cloud assembly. Records
        every skinned part: its mesh, whether it was transient, the saved copy,
        its leader component, and the groom assets. Never touches the cast asset."""
        name = self.results[-1]["asset"]
        dest = "%s/%s" % (BAKE_ROOT, name)
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        parts = []
        try:
            comps = self.actor.get_components_by_class(unreal.SkinnedMeshComponent)
        except Exception as exc:  # noqa: BLE001
            C.warn("bake %s: %s" % (name, exc))
            return [{"error": str(exc)}]
        for c in comps:
            entry = {"component": c.get_name(), "class": c.get_class().get_name()}
            mesh = None
            for getter in ("get_skinned_asset", "get_skeletal_mesh_asset"):
                fn = getattr(c, getter, None)
                if fn is not None:
                    try:
                        mesh = fn()
                        break
                    except Exception:  # noqa: BLE001
                        continue
            try:
                leader = c.get_editor_property("leader_pose_component")
                entry["leader"] = leader.get_name() if leader else None
            except Exception:  # noqa: BLE001
                pass
            if mesh is None:
                parts.append(entry)
                continue
            path = mesh.get_path_name()
            entry["mesh"] = path
            entry["transient"] = transient_path(path)
            if entry["transient"]:
                new_name = "SKM_%s_%s" % (name.replace("MHC_ITH_", ""), c.get_name())
                try:
                    copy = tools.duplicate_asset(new_name, dest, mesh)
                    if copy is not None and unreal.EditorAssetLibrary.save_loaded_asset(copy, False):
                        entry["saved"] = copy.get_path_name()
                    else:
                        entry["error"] = "duplicate/save returned nothing"
                except Exception as exc:  # noqa: BLE001
                    entry["error"] = str(exc)
            try:
                entry["materials"] = [m.get_path_name() if m else None for m in c.get_materials()]
            except Exception:  # noqa: BLE001
                pass
            parts.append(entry)
        try:
            grooms = []
            groom_cls = getattr(unreal, "GroomComponent", None)
            if groom_cls is not None:
                for g in self.actor.get_components_by_class(groom_cls):
                    asset = g.get_editor_property("groom_asset")
                    grooms.append({"component": g.get_name(), "groom": asset.get_path_name() if asset else None})
            if grooms:
                parts.append({"grooms": grooms})
        except Exception as exc:  # noqa: BLE001
            C.warn("bake grooms %s: %s" % (name, exc))
        C.log("bake %s: %d parts, %d saved under %s" % (name, len(parts), sum(1 for p in parts if p.get("saved")), dest))
        return parts

    def meshes_compiling(self):
        """True while any skinned mesh of the actor is still compiling, False
        when none is, None when this build doesn't tell us."""
        known, busy = False, False
        try:
            comps = self.actor.get_components_by_class(unreal.SkinnedMeshComponent)
        except Exception:  # noqa: BLE001
            return None
        for c in comps:
            mesh = None
            for getter in ("get_skinned_asset", "get_skeletal_mesh_asset"):
                fn = getattr(c, getter, None)
                if fn is not None:
                    try:
                        mesh = fn()
                        break
                    except Exception:  # noqa: BLE001
                        continue
            if mesh is None:
                continue
            fn = getattr(mesh, "is_compiling", None)
            if fn is None:
                continue
            try:
                busy = busy or bool(fn())
                known = True
            except Exception:  # noqa: BLE001
                continue
        mgr = getattr(unreal, "AssetCompilingManager", None)
        if mgr is not None:
            for name in ("get_num_remaining_assets", "get_num_remaining_jobs"):
                fn = getattr(mgr, name, None)
                if fn is None:
                    continue
                try:
                    busy = busy or fn() > 0
                    known = True
                    break
                except Exception:  # noqa: BLE001
                    continue
        return busy if known else None

    def ready(self):
        """Meshes built (or the time limits reached): shoot."""
        r = self.results[-1]
        age = time.time() - self.spawned_at
        if age < self.settle_min_s:
            return False
        compiling = self.meshes_compiling()
        limit = self.settle_max_s if compiling is not None else self.settle_blind_s
        if compiling is not False and age < limit:
            if not r.get("settleLogged"):
                C.log("%s: waiting for meshes (compiling=%s, up to %.0f s)" % (r["asset"], compiling, limit))
                r["settleLogged"] = True
            return False
        r["settleSeconds"] = round(age, 1)
        r["compiling"] = compiling
        box = self.person_bounds()
        C.log("%s: shooting after %.0f s (compiling=%s); framed on %s, box origin %s extent %s" %
              (r["asset"], age, compiling, ",".join(box[2]), [round(v) for v in box[0]], [round(v) for v in box[1]]))
        return True

    def person_bounds(self):
        parts = []
        try:
            comps = self.actor.get_components_by_class(unreal.PrimitiveComponent)
        except Exception as exc:  # noqa: BLE001
            C.warn("components: %s" % exc)
            comps = []
        errors = []
        for c in comps:
            try:   # PrimitiveComponent.bounds isn't exposed to Python (PC, 16 Dec): use the Kismet call
                o, e, _radius = unreal.SystemLibrary.get_component_bounds(c)
                parts.append((c.get_name(), (o.x, o.y, o.z), (e.x, e.y, e.z)))
            except Exception as exc:  # noqa: BLE001
                errors.append(str(exc))
        if errors and self.results and "partErrors" not in self.results[-1]:
            self.results[-1]["partErrors"] = errors[:5]
            C.warn("component bounds: %d of %d failed, e.g. %s" % (len(errors), len(comps), errors[0]))
        if self.results and "parts" not in self.results[-1]:
            self.results[-1]["parts"] = [[n, list(o), list(e)] for n, o, e in parts]
            for n, o, e in parts:
                C.log("  part %s origin %s extent %s" % (n, [round(v) for v in o], [round(v) for v in e]))
        box = person_box(parts, RIG_Z)
        if box is None:   # last resort: the actor's own bounds
            o, e = self.actor.get_actor_bounds(False)
            box = actor_box((o.x, o.y, o.z), (e.x, e.y, e.z), RIG_Z)
        return box

    # -- tick ---------------------------------------------------------------
    def tick(self, _dt):
        # take_high_res_screenshot can pump Slate, which calls tick again from
        # inside take_shot before self.shot moves on (PC, 16 Dec: five copies
        # of body_000). Never run two ticks at once.
        if self.in_tick:
            return
        self.in_tick = True
        try:
            self.step()
        finally:
            self.in_tick = False

    def step(self):
        try:
            if time.time() - self.start > self.timeout:
                C.warn("timeout after %.0f s" % self.timeout)
                self.finish()
                return
            if self.phase != "setup" and self.ram_over():
                self.finish()
                return
            if self.wait > 0:
                self.wait -= 1
                return
            if self.phase == "setup":
                # Spawning returns None until the editor world is a real /Game
                # level (it starts as /Engine/Maps/Entry): wait for one.
                world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
                path = world.get_path_name() if world else ""
                if not path.startswith("/Game/"):
                    if not self.waiting_logged:
                        C.log("waiting for a /Game level to open (now %s)" % (path or None))
                        self.waiting_logged = True
                    return
                if not self.setup():
                    self.finish()
                    return
                self.phase = "shoot"
                if not self.open_next():
                    self.finish()
                return
            if self.task is not None:   # wait for the screenshot to be written (max 300 ticks)
                self.task_ticks += 1
                try:
                    done = self.task.is_task_done()
                except Exception:  # noqa: BLE001
                    done = self.task_ticks > 20
                if not done and self.task_ticks < 300:
                    return
                self.task, self.task_ticks = None, 0
            if self.actor is None and self.character is not None:
                if self.try_spawn():
                    self.wait = self.settle
                    self.spawned_at = time.time()
                    return
                if self.spawn_tries < SPAWN_TRIES:
                    self.wait = 30
                    return
                if not self.editor_open and os.environ.get("ITH_PORTRAIT_EDITOR_FALLBACK", "1") == "1":
                    C.log("%s: no actor without the asset editor; opening it" % self.results[-1]["asset"])
                    if self.added_by_us:   # let the toolkit add it itself, as in the editor flow
                        try:
                            if self.sub.is_object_added_for_editing(self.character):
                                self.sub.remove_object_to_edit(self.character)
                        except Exception as exc:  # noqa: BLE001
                            C.warn("release before the editor: %s" % exc)
                        self.added_by_us = False
                    if self.open_editor():
                        self.spawn_tries = 0
                        self.wait = OPEN_WAIT
                        return
                C.warn("%s: spawn_meta_human_actor returned None %d times" % (self.results[-1]["asset"], self.spawn_tries))
                self.results[-1]["error"] = "spawn returned None"
                if not self.open_next():
                    self.finish()
                return
            if self.actor is not None and self.shot == 0 and not self.ready():
                self.wait = 30
                return
            if self.actor is not None and self.shot < len(SHOTS):
                self.shot += 1
                self.take_shot_index(self.shot - 1)
                return
            if self.actor is not None and self.bake and not self.results[-1].get("baked"):
                self.results[-1]["baked"] = self.bake_parts()
                return
            if not self.open_next():
                self.finish()
        except Exception as exc:  # noqa: BLE001
            C.warn("tick: %s" % exc)
            self.finish()

    def finish(self):
        if self.finished:
            return
        self.finished = True
        try:
            if self.handle is not None:
                handle, self.handle = self.handle, None
                unreal.unregister_slate_post_tick_callback(handle)
            self.close_current()
            planned = sum(len(SHOTS) for _ in self.names)
            written = 0
            for r in self.results:
                r["written"] = [f for f in r["shots"] if os.path.isfile(f)]
                written += len(r["written"])
            todo, _done, later, gave_up = portrait_batch(self.all_names, self.dir, 1, read_ledger(self.dir),
                                                         self.max_tries, read_ledger(self.dir, ram_path),
                                                         self.max_ram_stops)
            path = C.write_report("portraits.json", {"script": "ith_chr_portraits", "dir": self.dir,
                                                     "results": self.results, "gaveUp": gave_up,
                                                     "ramStopped": self.ram_tripped, "problems": C.problems()})
            line = "ITH_CHR_PORTRAITS=%d/%d left=%d gaveup=%d %s" % (written, planned, len(todo) + len(later),
                                                                     len(gave_up), path)
            print(line)
            C.log(line)
        except Exception as exc:  # noqa: BLE001
            print("ITH_CHR_PORTRAITS=error %s" % exc)
            C.warn("finish: %s" % exc)
        finally:
            try:
                self.remove_spawned()   # the open world is never saved
            finally:
                if os.environ.get("ITH_PORTRAIT_NO_QUIT") != "1":
                    unreal.SystemLibrary.quit_editor()


def main():
    if unreal is None:
        print("ith_chr_portraits needs the Unreal Editor (runner run_script_editor).")
        return 2
    if getattr(unreal, "MetaHumanCharacterEditorSubsystem", None) is None:
        print("ITH_CHR_PORTRAITS=0/0 plugin-missing")
        return 1
    # Opening a MetaHuman compiles its skinned assets several at a time (about
    # 4.6 GB each) and pushed Tony's PC past its RAM cap (16 Dec): one at a time.
    cmds = ["Editor.AsyncSkinnedAssetCompilationMaxConcurrency 1",
            "Editor.AsyncTextureCompilationMaxConcurrency 1"]
    if os.environ.get("ITH_PORTRAIT_LOWMEM", "1") == "1":
        cmds += list(LOWMEM_CVARS)
    for cmd in cmds:
        try:
            unreal.SystemLibrary.execute_console_command(None, cmd)
        except Exception as exc:  # noqa: BLE001
            C.warn("%s: %s" % (cmd, exc))
    try:
        return start()
    except Exception as exc:  # noqa: BLE001  never leave the editor running for the runner's timeout
        print("ITH_CHR_PORTRAITS=error %s" % exc)
        C.warn("start: %s" % exc)
        if os.environ.get("ITH_PORTRAIT_NO_QUIT") != "1":
            unreal.SystemLibrary.quit_editor()
        return 1


def start():
    wanted = portrait_names(os.environ.get("ITH_PORTRAITS"))
    per_run = max(1, C.env_int("ITH_PORTRAITS_PER_RUN", "1"))
    d = out_dir()
    max_tries = max(1, C.env_int("ITH_PORTRAIT_TRIES", str(MAX_TRIES)))
    todo, done, later, gave_up = portrait_batch(wanted, d, per_run, read_ledger(d), max_tries,
                                                read_ledger(d, ram_path),
                                                max(1, C.env_int("ITH_PORTRAIT_RAM_STOPS", str(MAX_RAM_STOPS))))
    C.log("portraits: %d this run, %d already shot, %d for later runs, %d given up (%s)" %
          (len(todo), len(done), len(later), len(gave_up), ", ".join(gave_up) or "none"))
    if not todo:
        line = "ITH_CHR_PORTRAITS=0/0 left=0 gaveup=%d all-done" % len(gave_up)
        print(line)
        C.log(line)
        if os.environ.get("ITH_PORTRAIT_NO_QUIT") != "1":
            unreal.SystemLibrary.quit_editor()
        return 0
    job = Job(todo, wanted)
    job.handle = unreal.register_slate_post_tick_callback(job.tick)
    C.log("portraits: %s queued; the editor quits when done" % ", ".join(todo))
    return 0


if __name__ == "__main__":
    main()
