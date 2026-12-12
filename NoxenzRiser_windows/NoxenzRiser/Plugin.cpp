#include <juce_audio_utils/juce_audio_utils.h>
using namespace juce;

static const int kBars[] = {2, 4, 8, 16};
static const int kPat[4][4] = {{1,2,4,8},{1,1,2,4},{2,2,4,8},{2,4,6,8}};
struct Genre { const char* name; int bars, pat; float pitch, roll, riser, drop; bool gap; };
static const Genre kGenres[] = {
  {"House",2,1,5,.6f,.6f,.7f,true}, {"Tech house",2,0,7,.7f,.5f,.8f,true},
  {"Techno",3,0,3,.55f,.7f,.8f,false}, {"Melodic techno",3,1,12,.35f,.75f,.75f,true},
  {"Trance",3,0,12,.65f,.8f,.7f,true}, {"Hardstyle",2,2,12,.75f,.75f,1,true},
  {"Dubstep",2,0,12,.7f,.6f,1,true}, {"Drum & bass",3,1,7,.65f,.6f,.9f,true},
  {"Trap",2,3,12,.8f,.4f,.95f,true}};

struct Sample { AudioBuffer<float> data; double rate = 44100; };
using SamplePtr = std::shared_ptr<Sample>;

class Noxenz : public AudioProcessor {
public:
  AudioProcessorValueTreeState p;
  File files[2];  // 0 = snare, 1 = riser

  Noxenz() : AudioProcessor(BusesProperties().withOutput("Out", AudioChannelSet::stereo(), true)),
             p(*this, nullptr, "NOXENZ", layout()) {}

  static AudioProcessorValueTreeState::ParameterLayout layout() {
    AudioProcessorValueTreeState::ParameterLayout l;
    auto knob = [&](const char* id, const char* name, float max, float def) {
      l.add(std::make_unique<AudioParameterFloat>(ParameterID{id,1}, name, 0.0f, max, def)); };
    l.add(std::make_unique<AudioParameterChoice>(ParameterID{"bars",1}, "Battute", StringArray{"2","4","8","16"}, 2));
    l.add(std::make_unique<AudioParameterChoice>(ParameterID{"pat",1}, "Rullata", StringArray{"1-2-4-8","1-1-2-4","2-2-4-8","2-4-6-8"}, 0));
    l.add(std::make_unique<AudioParameterBool>(ParameterID{"gap",1}, "Pausa prima del drop", true));
    knob("pitch", "Salita (semitoni)", 24, 7);
    knob("roll", "Rullata", 1, .65f); knob("riser", "Riser", 1, .6f); knob("drop", "Drop", 1, .8f);
    return l;
  }
  float get(const char* id) const { return p.getRawParameterValue(id)->load(); }
  void set(const char* id, float v) {
    auto* q = p.getParameter(id);
    q->beginChangeGesture(); q->setValueNotifyingHost(q->convertTo0to1(v)); q->endChangeGesture();
  }

  bool load(int i, const File& f) {
    AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> r(fm.createReaderFor(f));
    if (r == nullptr || r->lengthInSamples < 2) return false;
    auto s = std::make_shared<Sample>();
    const int len = (int) jmin(r->lengthInSamples, (int64) (r->sampleRate * 30));
    s->data.setSize(2, len); r->read(&s->data, 0, len, 0, true, true); s->rate = r->sampleRate;
    { const SpinLock::ScopedLockType sl(lock); std::swap(smp[i], s); }
    files[i] = f; return true;
  }

  void prepareToPlay(double sr, int) override { rate = sr; active = false; }
  void releaseResources() override {}

  void processBlock(AudioBuffer<float>& out, MidiBuffer& midi) override {
    ScopedNoDenormals nd; out.clear();
    double bpm = 128; bool playing = false;
    if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) {
      bpm = pos->getBpm().orFallback(128.0); playing = pos->getIsPlaying(); }
    if (wasPlaying && !playing) active = false;
    wasPlaying = playing;
    const SpinLock::ScopedTryLockType sl(lock);
    auto ev = midi.begin();
    for (int n = 0; n < out.getNumSamples(); ++n) {
      for (; ev != midi.end() && (*ev).samplePosition <= n; ++ev) {
        auto m = (*ev).getMessage();
        if (m.isNoteOn()) { active = true; beat = nextHit = 0; hitAge = -1; hitPos = loopPos = subPhase = 0; }
        if (m.isAllSoundOff()) active = false;
      }
      if (!active) continue;
      const Sample* snare = sl.isLocked() ? smp[0].get() : nullptr;
      const Sample* riser = sl.isLocked() ? smp[1].get() : nullptr;
      const double build = kBars[(int) get("bars")] * 4.0, end = build - (get("gap") > .5f ? 1.0 : 0.0);
      const float semi = get("pitch"), noise = rnd.nextFloat() * 2 - 1;
      float v[2] = {0, 0};
      if (beat < end) {
        const double x = beat / build;
        const int stage = x < .5 ? 0 : x < .75 ? 1 : x < .875 ? 2 : 3;
        if (beat >= nextHit) {
          nextHit += 1.0 / kPat[(int) get("pat")][stage];
          hitAge = 0; hitPos = 0;
          hitRate = std::pow(2.0, semi * x / 12.0); hitGain = get("roll") * (float) (.25 + .75 * x);
        }
        if (hitAge >= 0) {
          const float fade = jmin(1.0f, hitAge / 64.0f);
          if (snare) add(v, *snare, hitPos, hitRate, hitGain * fade, false);
          else { const float s = noise * std::exp(-hitAge / (float) (rate * .03)) * hitGain * .6f; v[0] += s; v[1] += s; }
          ++hitAge;
        }
        const float g = get("riser") * (float) (.03 + .97 * x * x);
        if (riser) add(v, *riser, loopPos, std::pow(2.0, semi * x / 12.0), g, true);
        else {
          lp += (float) (.01 + .8 * x * x) * (noise - lp);
          const float s = lp * g * .5f; v[0] += s; v[1] += s;
        }
      } else if (beat >= build) {
        const double sec = (beat - build) * 60.0 / bpm;
        subPhase += MathConstants<double>::twoPi * (45.0 + 135.0 * std::exp(-sec * 18.0)) / rate;
        const float s = get("drop") * (float) (std::sin(subPhase) * std::exp(-sec * 1.6) * .8 + noise * std::exp(-sec * 3.0) * .25);
        v[0] += s; v[1] += s;
        if (beat >= build + 8) active = false;
      }
      for (int c = 0; c < out.getNumChannels(); ++c) out.setSample(c, n, std::tanh(v[c % 2]));
      beat += bpm / 60.0 / rate;
    }
  }

  void getStateInformation(MemoryBlock& d) override {
    auto s = p.copyState();
    s.setProperty("snare", files[0].getFullPathName(), nullptr);
    s.setProperty("riser", files[1].getFullPathName(), nullptr);
    if (auto xml = s.createXml()) copyXmlToBinary(*xml, d);
  }
  void setStateInformation(const void* d, int size) override {
    if (auto xml = getXmlFromBinary(d, size)) {
      auto s = ValueTree::fromXml(*xml); p.replaceState(s);
      const char* key[] = {"snare", "riser"};
      for (int i = 0; i < 2; ++i) { const String path = s[key[i]].toString(); if (path.isNotEmpty()) load(i, File(path)); }
    }
  }

  AudioProcessorEditor* createEditor() override;
  bool hasEditor() const override { return true; }
  const String getName() const override { return "Noxenz Riser"; }
  bool acceptsMidi() const override { return true; }
  bool producesMidi() const override { return false; }
  double getTailLengthSeconds() const override { return 0; }
  int getNumPrograms() override { return 1; }
  int getCurrentProgram() override { return 0; }
  void setCurrentProgram(int) override {}
  const String getProgramName(int) override { return {}; }
  void changeProgramName(int, const String&) override {}

private:
  void add(float* v, const Sample& s, double& pos, double speed, float gain, bool loop) {
    const int len = s.data.getNumSamples();
    if (pos >= len - 1) { if (!loop) return; pos = 0; }
    const int i = (int) pos; const float f = (float) (pos - i);
    for (int c = 0; c < 2; ++c) {
      const float* d = s.data.getReadPointer(c);
      v[c] += (d[i] + f * (d[i + 1] - d[i])) * gain;
    }
    pos += speed * s.rate / rate;
  }
  SpinLock lock; SamplePtr smp[2]; Random rnd;
  double rate = 44100, beat = 0, nextHit = 0, hitPos = 0, loopPos = 0, hitRate = 1, subPhase = 0;
  float hitGain = 0, lp = 0; int hitAge = -1; bool active = false, wasPlaying = false;
};

class Editor : public AudioProcessorEditor {
  Noxenz& n;
  ComboBox genre, bars, pat; ToggleButton gap{"Pausa prima del drop"};
  TextButton load[2], random{"RANDOMIZZA"};
  Slider knobs[4]; Label names[4];
  std::unique_ptr<FileChooser> chooser;
  using A = AudioProcessorValueTreeState;
  std::unique_ptr<A::SliderAttachment> sa[4];
  std::unique_ptr<A::ComboBoxAttachment> ba, pa;
  std::unique_ptr<A::ButtonAttachment> ga;
  const Colour magenta{0xffe0359e}, violet{0xff7b4fe0}, cyan{0xff33d0e0};

  void refresh() {
    for (int i = 0; i < 2; ++i)
      load[i].setButtonText(String(i == 0 ? "Snare: " : "Riser: ") + (n.files[i].existsAsFile() ? n.files[i].getFileName() : String("carica file...")));
  }
public:
  Editor(Noxenz& x) : AudioProcessorEditor(x), n(x) {
    for (int i = 0; i < 9; ++i) genre.addItem(kGenres[i].name, i + 1);
    genre.setTextWhenNothingSelected("Scegli il genere");
    genre.onChange = [this] {
      const int i = genre.getSelectedItemIndex(); if (i < 0) return;
      const auto& g = kGenres[i];
      n.set("bars", (float) g.bars); n.set("pat", (float) g.pat); n.set("gap", g.gap ? 1.f : 0.f);
      n.set("pitch", g.pitch); n.set("roll", g.roll); n.set("riser", g.riser); n.set("drop", g.drop);
    };
    bars.addItemList({"2 battute","4 battute","8 battute","16 battute"}, 1);
    pat.addItemList({"Rullata 1-2-4-8","Rullata 1-1-2-4","Rullata 2-2-4-8","Rullata 2-4-6-8"}, 1);
    for (auto* c : std::initializer_list<Component*>{&genre, &bars, &pat, &gap, &random}) addAndMakeVisible(c);
    ba = std::make_unique<A::ComboBoxAttachment>(n.p, "bars", bars);
    pa = std::make_unique<A::ComboBoxAttachment>(n.p, "pat", pat);
    ga = std::make_unique<A::ButtonAttachment>(n.p, "gap", gap);
    const char* ids[] = {"pitch","roll","riser","drop"};
    const char* labels[] = {"Salita","Rullata","Riser","Drop"};
    for (int i = 0; i < 4; ++i) {
      knobs[i].setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
      knobs[i].setTextBoxStyle(Slider::TextBoxBelow, false, 60, 18);
      knobs[i].setColour(Slider::rotarySliderFillColourId, i % 2 ? violet : cyan);
      knobs[i].setColour(Slider::thumbColourId, magenta);
      addAndMakeVisible(knobs[i]);
      sa[i] = std::make_unique<A::SliderAttachment>(n.p, ids[i], knobs[i]);
      knobs[i].setNumDecimalPlacesToDisplay(i == 0 ? 0 : 2);
      names[i].setText(labels[i], dontSendNotification);
      names[i].setJustificationType(Justification::centred); addAndMakeVisible(names[i]);
    }
    for (int i = 0; i < 2; ++i) {
      addAndMakeVisible(load[i]);
      load[i].onClick = [this, i] {
        chooser = std::make_unique<FileChooser>("Scegli un campione", n.files[i], "*.wav;*.aif;*.aiff;*.mp3;*.flac");
        chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
          [this, i](const FileChooser& c) { if (c.getResult().existsAsFile()) { n.load(i, c.getResult()); refresh(); } });
      };
    }
    random.setColour(TextButton::buttonColourId, violet);
    random.onClick = [this] {
      auto& r = Random::getSystemRandom();
      n.set("pat", (float) r.nextInt(4)); n.set("gap", (float) r.nextInt(2)); n.set("pitch", (float) r.nextInt(13));
      for (auto* id : {"roll","riser","drop"}) n.set(id, .4f + .55f * r.nextFloat());
    };
    refresh(); setSize(560, 400);
  }
  void paint(Graphics& g) override {
    g.fillAll(Colour(0xff060608));
    g.setGradientFill(ColourGradient(magenta, 20, 0, cyan, 540, 0, false));
    Path w; w.startNewSubPath(20, 62);
    for (int x = 20; x <= 540; x += 4) w.lineTo((float) x, 62 + 12 * std::sin(x * .09f) * std::sin((x - 20) * MathConstants<float>::pi / 520));
    g.strokePath(w, PathStrokeType(1.5f));
    g.setFont(Font(FontOptions(32.0f, Font::bold)));
    g.drawText("N O X E N Z", 0, 10, getWidth(), 40, Justification::centred);
  }
  void resized() override {
    genre.setBounds(20, 90, 340, 30); random.setBounds(370, 90, 170, 30);
    bars.setBounds(20, 130, 140, 28); pat.setBounds(170, 130, 190, 28); gap.setBounds(370, 130, 180, 28);
    for (int i = 0; i < 4; ++i) { names[i].setBounds(20 + i * 130, 175, 130, 20); knobs[i].setBounds(20 + i * 130, 195, 130, 100); }
    load[0].setBounds(20, 315, 520, 30); load[1].setBounds(20, 355, 520, 30);
  }
};

AudioProcessorEditor* Noxenz::createEditor() { return new Editor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Noxenz(); }
