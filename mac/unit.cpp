#include "factory.hpp"
#include <AudioUnitSDK/AUPlugInDispatch.h>
#include <AudioUnitSDK/MusicDeviceBase.h>
#include <sstream>
class DNAUnit final : public ausdk::MusicDeviceBase {
  dna::Kit kit;
  bool loaded = false;
  dna::Sampler sampler;
  struct Trigger {
    UInt32 offset;
    UInt8 note, velocity;
  };
  std::array<Trigger, 512> queue{};
  unsigned count = 0;

public:
  explicit DNAUnit(AudioComponentInstance ci) : MusicDeviceBase(ci, 0, 1) {}
  bool StreamFormatWritable(AudioUnitScope, AudioUnitElement) override {
    return true;
  }
  bool CanScheduleParameters() const noexcept AUSDK_RTSAFE override {
    return false;
  }
  OSStatus SaveState(CFPropertyListRef *out) override {
    if (!out)
      return kAudio_ParamError;
    auto status = MusicDeviceBase::SaveState(out);
    if (status != noErr || !loaded)
      return status;
    try {
      std::ostringstream bytes;
      dna::writeKit(kit, bytes);
      auto serialized = bytes.str();
      auto data = CFDataCreate(
          nullptr, reinterpret_cast<const UInt8 *>(serialized.data()),
          serialized.size());
      if (!data)
        return kAudio_ParamError;
      auto dict = CFDictionaryCreateMutableCopy(
          nullptr, 0, static_cast<CFDictionaryRef>(*out));
      if (!dict) {
        CFRelease(data);
        return kAudio_ParamError;
      }
      CFDictionarySetValue(dict, CFSTR("DrumDNAKit"), data);
      CFRelease(data);
      CFRelease(*out);
      *out = dict;
      return noErr;
    } catch (...) {
      return kAudio_ParamError;
    }
  }
  OSStatus RestoreState(CFPropertyListRef state) override {
    if (!state || CFGetTypeID(state) != CFDictionaryGetTypeID())
      return kAudio_ParamError;
    auto status = MusicDeviceBase::RestoreState(state);
    if (status != noErr)
      return status;
    auto data = static_cast<CFDataRef>(CFDictionaryGetValue(
        static_cast<CFDictionaryRef>(state), CFSTR("DrumDNAKit")));
    if (!data)
      return noErr;
    if (CFGetTypeID(data) != CFDataGetTypeID() ||
        CFDataGetLength(data) > 400000000)
      return kAudio_ParamError;
    try {
      std::istringstream input(
          std::string(reinterpret_cast<const char *>(CFDataGetBytePtr(data)),
                      CFDataGetLength(data)));
      kit = dna::readKit(input);
      loaded = true;
      count = 0;
      sampler = {};
      return noErr;
    } catch (...) {
      return kAudio_ParamError;
    }
  }
  OSStatus Initialize() override {
    try {
      if (!loaded)
        kit = dna::initialKit();
      loaded = true;
    } catch (...) {
      return kAudioUnitErr_FailedInitialization;
    }
    count = 0;
    sampler = {};
    return MusicDeviceBase::Initialize();
  }
  OSStatus HandleNoteOn(UInt8, UInt8 note, UInt8 velocity,
                        UInt32 offset) override {
    if (count == queue.size())
      return kAudioUnitErr_TooManyFramesToProcess;
    unsigned i = count++;
    while (i && queue[i - 1].offset > offset) {
      queue[i] = queue[i - 1];
      --i;
    }
    queue[i] = {offset, note, velocity};
    return noErr;
  }
  OSStatus HandleNoteOff(UInt8, UInt8, UInt8, UInt32) override { return noErr; }
  OSStatus Render(AudioUnitRenderActionFlags &flags, const AudioTimeStamp &,
                  UInt32 frames) AUSDK_RTSAFE override {
    auto &bus = Output(0);
    auto &buffers = bus.GetBufferList();
    if (buffers.mNumberBuffers != 2)
      return kAudioUnitErr_FormatNotSupported;
    float *channels[18]{};
    for (int c = 0; c < 2; c++) {
      auto &b = buffers.mBuffers[c];
      if (!b.mData || b.mDataByteSize < frames * sizeof(float))
        return kAudioUnitErr_FormatNotSupported;
      channels[c] = static_cast<float *>(b.mData);
      std::fill_n(channels[c], frames, 0.f);
    }
    UInt32 pos = 0;
    for (unsigned i = 0; i <= count; i++) {
      auto end = i == count ? frames : std::min(queue[i].offset, frames);
      for (int c = 2; c < 18; c++)
        channels[c] = channels[c % 2];
      sampler.render(kit, channels, end - pos,
                     bus.GetStreamFormat().mSampleRate);
      channels[0] += end - pos;
      channels[1] += end - pos;
      pos = end;
      if (i < count)
        for (int id = 0; id < 64; id++)
          if (kit.pads[id].note == queue[i].note)
            sampler.hit(kit, id, queue[i].velocity);
    }
    count = 0;
    flags &= ~kAudioUnitRenderAction_OutputIsSilence;
    return noErr;
  }
};
AUSDK_COMPONENT_ENTRY(ausdk::AUMusicDeviceFactory, DNAUnit)
