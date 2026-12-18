#include "factory.hpp"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "public.sdk/source/main/pluginfactory.h"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include <sstream>
using namespace Steinberg;
using namespace Steinberg::Vst;
static const FUID processor(0x9D12DA14, 0xBC4D473B, 0x9F770C41, 0xC202AB63);
static const FUID controller(0x86FB813B, 0xF36943EF, 0x942E9B79, 0x40A32D03);
class Instrument final : public AudioEffect {
  dna::Kit kit;
  dna::Sampler sampler;

public:
  Instrument() { setControllerClass(controller); }
  static FUnknown *create(void *) {
    return static_cast<IAudioProcessor *>(new Instrument);
  }
  tresult PLUGIN_API initialize(FUnknown *host) override {
    auto result = AudioEffect::initialize(host);
    if (result != kResultOk)
      return result;
    try {
      kit = dna::initialKit();
    } catch (...) {
      return kResultFalse;
    }
    addEventInput(STR16("MIDI"));
    addAudioOutput(STR16("Master"), SpeakerArr::kStereo);
    for (auto label : {STR16("Kick"), STR16("Snare"), STR16("Clap"),
                       STR16("Closed Hat"), STR16("Open Hat"), STR16("Tom"),
                       STR16("Percussion"), STR16("Cymbal")})
      addAudioOutput(label, SpeakerArr::kStereo, kAux, 0);
    return kResultOk;
  }
  tresult PLUGIN_API setActive(TBool value) override {
    sampler = {};
    return AudioEffect::setActive(value);
  }
  tresult PLUGIN_API getState(IBStream *s) override {
    if (!s)
      return kResultFalse;
    try {
      std::ostringstream out;
      dna::writeKit(kit, out);
      auto bytes = out.str();
      int32 size = bytes.size(), n = 0;
      if (s->write(&size, 4, &n) != kResultOk || n != 4)
        return kResultFalse;
      return s->write(bytes.data(), size, &n) == kResultOk && n == size
                 ? kResultOk
                 : kResultFalse;
    } catch (...) {
      return kResultFalse;
    }
  }
  tresult PLUGIN_API setState(IBStream *s) override {
    if (!s)
      return kResultFalse;
    try {
      int32 size = 0, n = 0;
      if (s->read(&size, 4, &n) != kResultOk || n != 4 || size <= 0 ||
          size > 400000000)
        return kResultFalse;
      std::string bytes(size, 0);
      if (s->read(bytes.data(), size, &n) != kResultOk || n != size)
        return kResultFalse;
      std::istringstream in(bytes);
      kit = dna::readKit(in);
      sampler = {};
      return kResultOk;
    } catch (...) {
      return kResultFalse;
    }
  }
  tresult PLUGIN_API process(ProcessData &data) override {
    if (data.symbolicSampleSize != kSample32)
      return kResultFalse;
    float *channels[18]{};
    for (int b = 0; b < std::min(9, data.numOutputs); b++) {
      auto &bus = data.outputs[b];
      bus.silenceFlags = 0;
      for (int c = 0; c < std::min(2, bus.numChannels); c++) {
        auto p = bus.channelBuffers32[c];
        channels[2 * b + c] = p;
        if (p)
          std::fill_n(p, data.numSamples, 0.f);
      }
    }
    int32 offset = 0;
    auto until = [&](int32 end) {
      int count = end - offset;
      if (count <= 0)
        return;
      sampler.render(kit, channels, count, processSetup.sampleRate);
      for (auto &p : channels)
        if (p)
          p += count;
      offset = end;
    };
    if (data.inputEvents)
      for (int32 i = 0; i < data.inputEvents->getEventCount(); i++) {
        Event e{};
        if (data.inputEvents->getEvent(i, e) != kResultOk ||
            e.type != Event::kNoteOnEvent)
          continue;
        until(std::clamp(e.sampleOffset, offset, data.numSamples));
        for (int j = 0; j < 64; j++)
          if (kit.pads[j].note == e.noteOn.pitch)
            sampler.hit(kit, j, std::lround(e.noteOn.velocity * 127));
      }
    until(data.numSamples);
    return kResultOk;
  }
};
static FUnknown *makeController(void *) {
  return static_cast<IEditController *>(new EditController);
}
BEGIN_FACTORY_DEF("Rodgers Music", "", "")
DEF_CLASS2(INLINE_UID_FROM_FUID(processor), PClassInfo::kManyInstances,
           kVstAudioEffectClass, "DRUM DNA", 0, "Instrument|Drum", "0.1.0",
           kVstVersionString, Instrument::create)
DEF_CLASS2(INLINE_UID_FROM_FUID(controller), PClassInfo::kManyInstances,
           kVstComponentControllerClass, "DRUM DNA Controller", 0, "", "0.1.0",
           kVstVersionString, makeController)
END_FACTORY
