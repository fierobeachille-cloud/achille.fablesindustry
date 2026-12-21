"""Test de chargement d'un plugin CLAP (Suite 7), sans outil externe : charge la DLL, appelle clap_entry.init,
lit la fabrique de plugins et le descripteur, crée une instance, l'initialise, l'active, la traite une fois
(silence, 256 échantillons stéréo), puis la détruit. Usage : python tools/clap_smoke.py chemin/vers/Chrysalis.clap
"""
import ctypes as C
import sys

path = sys.argv[1]


class Version(C.Structure):
    _fields_ = [("major", C.c_uint32), ("minor", C.c_uint32), ("revision", C.c_uint32)]


class Descriptor(C.Structure):
    _fields_ = [("clap_version", Version), ("id", C.c_char_p), ("name", C.c_char_p), ("vendor", C.c_char_p),
                ("url", C.c_char_p), ("manual_url", C.c_char_p), ("support_url", C.c_char_p),
                ("version", C.c_char_p), ("description", C.c_char_p), ("features", C.POINTER(C.c_char_p))]


class Host(C.Structure):
    pass


GetExtension = C.CFUNCTYPE(C.c_void_p, C.POINTER(Host), C.c_char_p)
HostCallback = C.CFUNCTYPE(None, C.POINTER(Host))
Host._fields_ = [("clap_version", Version), ("host_data", C.c_void_p), ("name", C.c_char_p), ("vendor", C.c_char_p),
                 ("url", C.c_char_p), ("version", C.c_char_p), ("get_extension", GetExtension),
                 ("request_restart", HostCallback), ("request_process", HostCallback), ("request_callback", HostCallback)]


class Plugin(C.Structure):
    pass


PluginBool = C.CFUNCTYPE(C.c_bool, C.POINTER(Plugin))
PluginVoid = C.CFUNCTYPE(None, C.POINTER(Plugin))
Activate = C.CFUNCTYPE(C.c_bool, C.POINTER(Plugin), C.c_double, C.c_uint32, C.c_uint32)
Process = C.CFUNCTYPE(C.c_int32, C.POINTER(Plugin), C.c_void_p)
PluginExt = C.CFUNCTYPE(C.c_void_p, C.POINTER(Plugin), C.c_char_p)
Plugin._fields_ = [("desc", C.POINTER(Descriptor)), ("plugin_data", C.c_void_p), ("init", PluginBool),
                   ("destroy", PluginVoid), ("activate", Activate), ("deactivate", PluginVoid),
                   ("start_processing", PluginBool), ("stop_processing", PluginVoid), ("reset", PluginVoid),
                   ("process", Process), ("get_extension", PluginExt), ("on_main_thread", PluginVoid)]


class Factory(C.Structure):
    pass


Count = C.CFUNCTYPE(C.c_uint32, C.POINTER(Factory))
GetDesc = C.CFUNCTYPE(C.POINTER(Descriptor), C.POINTER(Factory), C.c_uint32)
Create = C.CFUNCTYPE(C.POINTER(Plugin), C.POINTER(Factory), C.POINTER(Host), C.c_char_p)
Factory._fields_ = [("get_plugin_count", Count), ("get_plugin_descriptor", GetDesc), ("create_plugin", Create)]


class AudioBuffer(C.Structure):
    _fields_ = [("data32", C.POINTER(C.POINTER(C.c_float))), ("data64", C.c_void_p), ("channel_count", C.c_uint32),
                ("latency", C.c_uint32), ("constant_mask", C.c_uint64)]


class EventsIn(C.Structure):
    pass


InSize = C.CFUNCTYPE(C.c_uint32, C.POINTER(EventsIn))
InGet = C.CFUNCTYPE(C.c_void_p, C.POINTER(EventsIn), C.c_uint32)
EventsIn._fields_ = [("ctx", C.c_void_p), ("size", InSize), ("get", InGet)]


class EventsOut(C.Structure):
    pass


OutPush = C.CFUNCTYPE(C.c_bool, C.POINTER(EventsOut), C.c_void_p)
EventsOut._fields_ = [("ctx", C.c_void_p), ("try_push", OutPush)]


class ProcessData(C.Structure):
    _fields_ = [("steady_time", C.c_int64), ("frames_count", C.c_uint32), ("transport", C.c_void_p),
                ("audio_inputs", C.POINTER(AudioBuffer)), ("audio_outputs", C.POINTER(AudioBuffer)),
                ("audio_inputs_count", C.c_uint32), ("audio_outputs_count", C.c_uint32),
                ("in_events", C.POINTER(EventsIn)), ("out_events", C.POINTER(EventsOut))]


class Entry(C.Structure):
    _fields_ = [("clap_version", Version), ("init", C.CFUNCTYPE(C.c_bool, C.c_char_p)),
                ("deinit", C.CFUNCTYPE(None)), ("get_factory", C.CFUNCTYPE(C.c_void_p, C.c_char_p))]


lib = C.WinDLL(path) if sys.platform == "win32" else C.CDLL(path)
entry = Entry.in_dll(lib, "clap_entry")
print("CLAP", f"{entry.clap_version.major}.{entry.clap_version.minor}.{entry.clap_version.revision}")
assert entry.init(path.encode())

factory = C.cast(entry.get_factory(b"clap.plugin-factory"), C.POINTER(Factory))
assert factory, "pas de fabrique"
count = factory.contents.get_plugin_count(factory)
assert count == 1, count
desc = factory.contents.get_plugin_descriptor(factory, 0).contents
features = []
i = 0
while desc.features[i]:
    features.append(desc.features[i].decode())
    i += 1
print("id :", desc.id.decode(), "| nom :", desc.name.decode(), "| éditeur :", desc.vendor.decode(),
      "| version :", desc.version.decode(), "| features :", ", ".join(features))

host_callbacks = [GetExtension(lambda h, name: None), HostCallback(lambda h: None)]
host = Host(Version(1, 2, 7), None, b"clap_smoke", b"Chrysalis", b"", b"1.0", host_callbacks[0],
            host_callbacks[1], host_callbacks[1], host_callbacks[1])
plugin = factory.contents.create_plugin(factory, C.byref(host), desc.id)
assert plugin, "création impossible"
p = plugin.contents
assert p.init(plugin), "init"
assert p.activate(plugin, 48000.0, 1, 256), "activate"
assert p.start_processing(plugin), "start_processing"

frames = 256
channels = [(C.c_float * frames)() for _ in range(2)]
outs = [(C.c_float * frames)() for _ in range(2)]
in_ptrs = (C.POINTER(C.c_float) * 2)(*[C.cast(c, C.POINTER(C.c_float)) for c in channels])
out_ptrs = (C.POINTER(C.c_float) * 2)(*[C.cast(c, C.POINTER(C.c_float)) for c in outs])
audio_in = AudioBuffer(in_ptrs, None, 2, 0, 0)
audio_out = AudioBuffer(out_ptrs, None, 2, 0, 0)
callbacks = [InSize(lambda e: 0), InGet(lambda e, i: None), OutPush(lambda e, ev: True)]
events_in = EventsIn(None, callbacks[0], callbacks[1])
events_out = EventsOut(None, callbacks[2])
data = ProcessData(0, frames, None, C.pointer(audio_in), C.pointer(audio_out), 1, 1, C.pointer(events_in),
                   C.pointer(events_out))

for _ in range(20):
    status = p.process(plugin, C.byref(data))
    assert status != 0, "process a échoué"

assert all(outs[0][i] == 0.0 for i in range(frames)), "silence en entrée -> silence en sortie"
p.stop_processing(plugin)
p.deactivate(plugin)
p.destroy(plugin)
entry.deinit()
print("OK : chargé, initialisé, activé, 20 blocs traités (silence -> silence), détruit")
