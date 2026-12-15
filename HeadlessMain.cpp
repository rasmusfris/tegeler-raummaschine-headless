#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <thread>
#include <atomic>
#include <csignal>
#include <iostream>
#include <fstream>
#include <sstream>
#include <cmath>
static std::atomic<bool> gRunning { true };
static void onSig (int) { gRunning = false; juce::MessageManager::getInstance()->stopDispatchLoop(); }

class PluginEditorWindow : public juce::DocumentWindow {
public:
    PluginEditorWindow (juce::AudioProcessor& p) : DocumentWindow ("Raummaschine", juce::Colours::black, DocumentWindow::allButtons) {
        setUsingNativeTitleBar (true);
        if (auto* ed = p.createEditor()) setContentOwned (ed, true);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
    }
    void closeButtonPressed() override { gRunning = false; juce::MessageManager::getInstance()->stopDispatchLoop(); }
};
class HeadlessHost : public juce::AudioIODeviceCallback {
public:
    juce::AudioPluginFormatManager formatManager;
    std::unique_ptr<juce::AudioPluginInstance> proc;
    juce::AudioDeviceManager dm;
    std::atomic<float> inL { 0.0f }, inR { 0.0f }, outL { 0.0f }, outR { 0.0f };
    juce::CriticalSection lock;
    juce::File presetDir { "/home/rasmus/raummaschine/presets" };
    juce::Array<juce::File> presetFiles;
    int currentPresetIdx = 0;

    HeadlessHost (const juce::String& vst3Path) {
        presetDir.createDirectory();
        formatManager.addDefaultFormats();
        juce::KnownPluginList pluginList;
        juce::OwnedArray<juce::PluginDescription> typesFound;
        juce::VST3PluginFormat vst3Format;
        pluginList.scanAndAddFile (vst3Path, true, typesFound, vst3Format);
        if (typesFound.isEmpty()) { std::cerr << "FEJL: Fandt ikke VST3\n"; std::exit (1); }
        juce::String err;
        proc = formatManager.createPluginInstance (*typesFound[0], 48000.0, 512, err);
        if (!proc) { std::cerr << "FEJL load: " << err << "\n"; std::exit (1); }
        juce::AudioProcessor::BusesLayout bl;
        bl.inputBuses.add (juce::AudioChannelSet::stereo());
        bl.outputBuses.add (juce::AudioChannelSet::stereo());
        proc->setBusesLayout (bl); proc->enableAllBuses();
        refreshPresets(); if (!presetFiles.isEmpty()) loadPreset (0);
        dm.initialise (2, 2, nullptr, true);
        for (auto* t : dm.getAvailableDeviceTypes()) {
            t->scanForDevices();
            for (auto& n : t->getDeviceNames (false)) {
                if (t->getTypeName() == "JACK") {
                    dm.setCurrentAudioDeviceType (t->getTypeName(), true);
                    juce::AudioDeviceManager::AudioDeviceSetup s;
                    s.inputDeviceName = t->getDeviceNames (true).contains (n) ? n : juce::String();
                    s.outputDeviceName = n; s.sampleRate = 48000.0; s.bufferSize = 512;
                    s.useDefaultInputChannels = false; s.useDefaultOutputChannels = false;
                    s.inputChannels.clear(); s.inputChannels.setRange (0, 2, true);
                    s.outputChannels.clear(); s.outputChannels.setRange (0, 2, true);
                    dm.setAudioDeviceSetup (s, true); break;
                }
            }
        }
        proc->prepareToPlay (48000.0, 512); dm.addAudioCallback (this);
    }
    ~HeadlessHost() override { dm.removeAudioCallback (this); dm.closeAudioDevice(); const juce::ScopedLock sl (lock); proc.reset(); }
    void audioDeviceAboutToStart (juce::AudioIODevice* d) override { const juce::ScopedLock sl (lock); if (proc) proc->prepareToPlay (d->getCurrentSampleRate(), d->getCurrentBufferSizeSamples()); }
    void audioDeviceStopped() override { const juce::ScopedLock sl (lock); if (proc) proc->releaseResources(); }
    void audioDeviceIOCallbackWithContext (const float* const* inCh, int numIn, float* const* outCh, int numOut, int numSamples, const juce::AudioIODeviceCallbackContext&) override {
        const juce::ScopedLock sl (lock); juce::AudioBuffer<float> buf (2, numSamples); buf.clear();
        float pInL = 0.0f, pInR = 0.0f, pOutL = 0.0f, pOutR = 0.0f;
        for (int ch = 0; ch < juce::jmin (2, numIn); ++ch) if (inCh[ch]) { buf.copyFrom (ch, 0, inCh[ch], numSamples); for (int i = 0; i < numSamples; ++i) { float v = std::abs (inCh[ch][i]); if (ch == 0) pInL = juce::jmax (pInL, v); else pInR = juce::jmax (pInR, v); } }
        juce::MidiBuffer midi; if (proc) proc->processBlock (buf, midi);
        for (int ch = 0; ch < numOut; ++ch) if (outCh[ch]) { if (ch < 2) { std::memcpy (outCh[ch], buf.getReadPointer (ch), sizeof (float) * (size_t) numSamples); for (int i = 0; i < numSamples; ++i) { float v = std::abs (outCh[ch][i]); if (ch == 0) pOutL = juce::jmax (pOutL, v); else pOutR = juce::jmax (pOutR, v); } } else std::memset (outCh[ch], 0, sizeof (float) * (size_t) numSamples); }
        inL.store (std::max (inL.load() * 0.996f, pInL)); inR.store (std::max (inR.load() * 0.996f, pInR)); outL.store (std::max (outL.load() * 0.996f, pOutL)); outR.store (std::max (outR.load() * 0.996f, pOutR));
    }
    void refreshPresets() { presetFiles.clear(); for (auto& f : presetDir.findChildFiles (juce::File::findFiles, false, "*.rmpreset")) presetFiles.add (f); presetFiles.sort(); }
    void deletePreset (int idx) { if (juce::isPositiveAndBelow (idx, presetFiles.size())) { presetFiles[idx].deleteFile(); refreshPresets(); if (currentPresetIdx >= presetFiles.size()) currentPresetIdx = juce::jmax (0, presetFiles.size() - 1); } }
    void savePreset (const juce::String& name) { if (!proc) return; juce::MemoryBlock mb; proc->getStateInformation (mb); auto f = presetDir.getChildFile (juce::File::createLegalFileName (name) + ".rmpreset"); f.replaceWithData (mb.getData(), mb.getSize()); refreshPresets(); currentPresetIdx = presetFiles.indexOf (f); }
    void loadPreset (int idx) { if (!proc || idx < 0 || idx >= presetFiles.size()) return; juce::MemoryBlock mb; if (presetFiles[idx].loadFileAsData (mb)) { proc->setStateInformation (mb.getData(), (int) mb.getSize()); currentPresetIdx = idx; } }
    juce::String getMetersJson() { return "{\"inL\":" + juce::String (inL.load(), 4) + ",\"inR\":" + juce::String (inR.load(), 4) + ",\"outL\":" + juce::String (outL.load(), 4) + ",\"outR\":" + juce::String (outR.load(), 4) + ",\"cpu\":" + juce::String (dm.getCpuUsage() * 100.0, 1) + "}"; }
    juce::String getStateJson() {
        juce::DynamicObject::Ptr root = new juce::DynamicObject(); root->setProperty ("program", currentPresetIdx);
        juce::Array<juce::var> progs; for (auto& f : presetFiles) progs.add (f.getFileNameWithoutExtension()); root->setProperty ("programs", progs);
        juce::Array<juce::var> params;
        if (proc) for (auto* p : proc->getParameters()) {
            juce::DynamicObject::Ptr po = new juce::DynamicObject(); juce::String pid = juce::String (p->getParameterIndex());
            if (auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (p)) pid = w->paramID;
            po->setProperty ("id", pid); po->setProperty ("name", p->getName (32)); po->setProperty ("norm", p->getValue()); po->setProperty ("text", p->getCurrentValueAsText()); params.add (juce::var (po.get()));
        }
        root->setProperty ("params", params); root->setProperty ("cpu", dm.getCpuUsage() * 100.0);
        if (auto* dev = dm.getCurrentAudioDevice()) { root->setProperty ("device", dev->getName()); root->setProperty ("sr", dev->getCurrentSampleRate()); root->setProperty ("buf", dev->getCurrentBufferSizeSamples()); }
        return juce::JSON::toString (juce::var (root.get()), false);
    }
    void setParam (const juce::String& id, float norm) { if (!proc) return; float c = juce::jlimit (0.0f, 1.0f, norm); juce::MessageManager::callAsync ([this, id, c]() { if (!proc) return; for (auto* p : proc->getParameters()) { juce::String pid = juce::String (p->getParameterIndex()); if (auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (p)) pid = w->paramID; if (pid == id || juce::String (p->getParameterIndex()) == id) { p->setValueNotifyingHost (c); break; } } }); }
    void setBuf (int sz) { auto s = dm.getAudioDeviceSetup(); s.bufferSize = sz; dm.setAudioDeviceSetup (s, true); }
};
static juce::String getQueryParam (const juce::String& path, const juce::String& key) { auto q = path.fromFirstOccurrenceOf ("?", false, false); for (auto& pair : juce::StringArray::fromTokens (q, "&", "")) if (pair.startsWith (key + "=")) return juce::URL::removeEscapeChars (pair.fromFirstOccurrenceOf ("=", false, false)); return {}; }
static void runHttpServer (HeadlessHost& host, int port) {
    int srv = ::socket (AF_INET, SOCK_STREAM, 0); int opt = 1; setsockopt (srv, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof (opt));
    sockaddr_in addr {}; addr.sin_family = AF_INET; addr.sin_addr.s_addr = INADDR_ANY; addr.sin_port = htons ((uint16_t) port);
    if (::bind (srv, (sockaddr*) &addr, sizeof (addr)) < 0) return; ::listen (srv, 16);
    while (gRunning.load()) {
        fd_set fds; FD_ZERO (&fds); FD_SET (srv, &fds); timeval tv { 0, 200000 }; if (select (srv + 1, &fds, nullptr, nullptr, &tv) <= 0) continue;
        int cli = ::accept (srv, nullptr, nullptr); if (cli < 0) continue; char buf[4096] {}; ssize_t n = ::read (cli, buf, sizeof (buf) - 1);
        if (n > 0) {
            auto parts = juce::StringArray::fromTokens (juce::String (buf, (size_t) n).upToFirstOccurrenceOf ("\r\n", false, false), " ", "");
            juce::String path = parts.size() > 1 ? parts[1] : "/"; juce::String body, ctype = "application/json";
            if (path.startsWith ("/api/meters")) body = host.getMetersJson();
            else if (path.startsWith ("/api/state")) body = host.getStateJson();
            else if (path.startsWith ("/api/param")) { host.setParam (getQueryParam (path, "id"), getQueryParam (path, "val").getFloatValue()); body = "{\"ok\":true}"; }
            else if (path.startsWith ("/api/program")) { int idx = getQueryParam (path, "idx").getIntValue(); juce::MessageManager::callAsync ([&host, idx] { host.loadPreset (idx); }); body = "{\"ok\":true}"; }
            else if (path.startsWith ("/api/delete")) { int idx = getQueryParam (path, "idx").getIntValue(); juce::MessageManager::callAsync ([&host, idx] { host.deletePreset (idx); }); body = "{\"ok\":true}"; }
            else if (path.startsWith ("/api/save")) { juce::String nm = getQueryParam (path, "name").trim(); if (nm.isNotEmpty()) juce::MessageManager::callAsync ([&host, nm] { host.savePreset (nm); }); body = "{\"ok\":true}"; }
            else if (path.startsWith ("/api/buf")) { int sz = getQueryParam (path, "sz").getIntValue(); host.setBuf (sz); if (sz == 8 || sz == 16 || sz == 32 || sz == 64 || sz == 128 || sz == 256 || sz == 512 || sz == 1024) { juce::String cmd = "(/home/rasmus/raummaschine/set_buf.sh " + juce::String (sz) + ") &"; ::system (cmd.toRawUTF8()); } body = "{\"ok\":true}"; }
            else if (path.startsWith ("/api/reboot")) { body = "{\"ok\":true}"; ::system ("(sleep 1 && sudo /sbin/reboot) &"); }
            else { ctype = "text/html; charset=utf-8"; std::ifstream f ("/home/rasmus/raummaschine/index.html"); std::stringstream ss; ss << f.rdbuf(); body = ss.str(); }
            juce::String hdr = "HTTP/1.1 200 OK\r\nContent-Type: " + ctype + "\r\nContent-Length: " + juce::String (body.getNumBytesAsUTF8()) + "\r\nConnection: close\r\n\r\n";
            ::write (cli, hdr.toRawUTF8(), hdr.getNumBytesAsUTF8()); ::write (cli, body.toRawUTF8(), body.getNumBytesAsUTF8());
        }
        ::close (cli);
    } ::close (srv);
}
int main (int argc, char* argv[]) {
    std::signal (SIGINT, onSig); std::signal (SIGTERM, onSig); int port = 8080; bool showGui = false; juce::String vst3Path = "/usr/local/lib/vst3/Raummaschine.vst3";
    for (int i = 1; i < argc; ++i) { juce::String arg (argv[i]); if (arg == "--gui") showGui = true; else if (arg.startsWith ("--vst3=")) vst3Path = arg.fromFirstOccurrenceOf ("=", false, false); else if (arg.getIntValue() > 0) port = arg.getIntValue(); }
    juce::ScopedJuceInitialiser_GUI juceInit; HeadlessHost host (vst3Path); std::unique_ptr<PluginEditorWindow> editorWin;
    if (showGui && host.proc != nullptr) editorWin = std::make_unique<PluginEditorWindow> (*host.proc);
    std::thread httpThread ([&] { runHttpServer (host, port); }); juce::MessageManager::getInstance()->runDispatchLoop(); httpThread.join(); return 0;
}
