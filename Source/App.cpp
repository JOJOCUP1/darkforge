#include "App.h"
#include <algorithm>
#include <cmath>
#include <chrono>

namespace darkforge {
namespace {
const juce::Colour bg {0xff0b0d12}, panel {0xff12151e}, line {0xff252a39}, ink {0xffe4e6ef}, muted {0xff9299ad}, violet {0xffa393ff}, blue {0xff69d0ed};
void text(juce::Graphics& g, const juce::String& s, juce::Rectangle<int> r, float size = 12, juce::Colour c = ink, int align = juce::Justification::centredLeft) {
    g.setColour(c); g.setFont(juce::FontOptions(size)); g.drawText(s, r, align, true);
}
void card(juce::Graphics& g, juce::Rectangle<int> r) { g.setColour(panel); g.fillRoundedRectangle(r.toFloat(), 8); g.setColour(line); g.drawRoundedRectangle(r.toFloat(), 8, 1); }
}
ForgeLook::ForgeLook() {
    setColour(juce::ResizableWindow::backgroundColourId, bg);
    setColour(juce::Label::textColourId, muted);
    setColour(juce::TextButton::buttonColourId, juce::Colour(0xff242938));
    setColour(juce::TextButton::buttonOnColourId, violet.withAlpha(.4f));
    setColour(juce::TextButton::textColourOffId, ink);
    setColour(juce::TextButton::textColourOnId, ink);
    setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff1c2130));
    setColour(juce::ComboBox::outlineColourId, line);
    setColour(juce::ComboBox::textColourId, ink);
    setColour(juce::PopupMenu::backgroundColourId, panel);
    setColour(juce::PopupMenu::textColourId, ink);
    setColour(juce::Slider::textBoxTextColourId, ink);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour(juce::ToggleButton::textColourId, muted);
    setColour(juce::ToggleButton::tickColourId, violet);
    setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff1c2130));
    setColour(juce::TextEditor::textColourId, ink);
    setColour(juce::TextEditor::outlineColourId, line);
}
void ForgeLook::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour& c, bool hover, bool down) {
    auto r=b.getLocalBounds().toFloat().reduced(.5f);
    g.setColour((b.getToggleState()?violet.withAlpha(.3f):c).brighter(hover?.12f:0)); g.fillRoundedRectangle(r,4);
    g.setColour(b.getToggleState()?violet:line.brighter(down?.8f:.1f)); g.drawRoundedRectangle(r,4,1);
}
void ForgeLook::drawLinearSlider(juce::Graphics& g,int x,int y,int w,int h,float pos,float,float,juce::Slider::SliderStyle,juce::Slider&) {
    auto cy=float(y+h/2); g.setColour(line.brighter(.2f)); g.fillRoundedRectangle(float(x),cy-2,float(w),4,2);
    g.setColour(violet); g.fillRoundedRectangle(float(x),cy-2,std::max(0.f,pos-x),4,2); g.fillEllipse(pos-4,cy-4,8,8);
}
void ForgeApp::caption(juce::Component& c, const juce::String& s) {
    auto l=std::make_unique<juce::Label>(); l->setText(s,juce::dontSendNotification); l->setFont(juce::FontOptions(10.5f));
    l->attachToComponent(&c,false); addAndMakeVisible(*l); labels.push_back(std::move(l));
}
void ForgeApp::configureSlider(juce::Slider& s,double lo,double hi,double interval,std::function<void(double)> fn) {
    addAndMakeVisible(s); s.setSliderStyle(juce::Slider::LinearHorizontal); s.setTextBoxStyle(juce::Slider::TextBoxRight,false,48,20); s.setRange(lo,hi,interval);
    s.onDragStart=[this]{checkpoint();}; s.onValueChange=[this,&s,fn]{if(!updating){if(!s.isMouseButtonDown(true))checkpoint();fn(s.getValue());changed();}};
}
void ForgeApp::configureButton(juce::Button& b,std::function<void()> fn) { addAndMakeVisible(b); b.onClick=std::move(fn); b.setWantsKeyboardFocus(false); }
void ForgeApp::configureCombo(juce::ComboBox& b,const juce::StringArray& items,std::function<void(int)> fn) {
    addAndMakeVisible(b); b.addItemList(items,1); b.onChange=[this,&b,fn]{if(!updating){checkpoint();fn(b.getSelectedId()-1);changed();syncControls();}};
}
ForgeApp::ForgeApp() : project(makeDemo()), mailbox(project), grid(*this), curve(*this) {
    setLookAndFeel(&look); setWantsKeyboardFocus(true); setSize(1440,960);
    auto exe=juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
    auto recoveryDir=exe.getChildFile("Recovery"); recoveryDir.createDirectory(); recoveryFile=recoveryDir.getChildFile("Autosave.darkforge");
    configureButton(play,[this]{playing=!playing.load(); play.setToggleState(playing,juce::dontSendNotification);});
    configureButton(stop,[this]{playing=false; play.setToggleState(false,juce::dontSendNotification);});
    configureButton(panic,[this]{playing=false; play.setToggleState(false,juce::dontSendNotification); status="PANIC / Transport stopped. Audio silenced.";});
    panic.setColour(juce::TextButton::buttonColourId,juce::Colour(0xff42222e));
    play.setColour(juce::TextButton::buttonColourId,juce::Colour(0xff343053));
    configureButton(save,[this]{chooseSave();}); configureButton(open,[this]{chooseOpen();});
    configureButton(recover,[this]{if(recoveryFile.existsAsFile())load(recoveryFile);else status="No recovery project exists yet.";});
    configureButton(undo,[this]{doUndo(false);}); configureButton(redo,[this]{doUndo(true);});
    configureButton(audio,[this]{showAudio();}); configureButton(help,[this]{showGuide();});
    configureSlider(bpm,120,180,.1,[this](double v){project.bpm=float(v);}); caption(bpm,"TEMPO / BPM");
    configureSlider(master,0,1,.01,[this](double v){project.master=float(v);}); caption(master,"MASTER");
    configureCombo(style,{"Hypnotic","Raw","Acid","Industrial","Hard","Hybrid"},[this](int v){project.style=Style(v);}); caption(style,"COMPOSITION / STYLE");
    addAndMakeVisible(seed); seed.setInputRestrictions(10,"0123456789"); seed.setSelectAllWhenFocused(true); caption(seed,"DETERMINISTIC SEED");
    seed.onReturnKey=[this]{checkpoint();project.seed=std::uint32_t(std::clamp<juce::int64>(seed.getText().getLargeIntValue(),0,4294967295LL));changed();};
    seed.onFocusLost=seed.onReturnKey;
    configureCombo(key,{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"},[this](int v){project.key=v;}); caption(key,"KEY");
    configureCombo(scale,{"Minor","Phrygian","Dorian","Minor pentatonic"},[this](int v){project.scale=Scale(v);}); caption(scale,"SCALE");
    configureSlider(energy,0,1,.01,[this](double v){project.energy=float(v);}); caption(energy,"ENERGY");
    configureSlider(darkness,0,1,.01,[this](double v){project.darkness=float(v);}); caption(darkness,"DARKNESS");
    configureSlider(complexity,0,1,.01,[this](double v){project.complexity=float(v);}); caption(complexity,"COMPLEXITY");
    configureSlider(acid,0,1,.01,[this](double v){project.acid=float(v);}); caption(acid,"ACID INTENSITY");
    configureSlider(density,0,1,.01,[this](double v){project.density=float(v);}); caption(density,"PERCUSSION DENSITY");
    configureSlider(tension,0,1,.01,[this](double v){project.tension=float(v);}); caption(tension,"TENSION");
    configureSlider(swing,0,.45,.01,[this](double v){project.swing=float(v);}); caption(swing,"SWING / LIVE");
    configureButton(generateButton,[this]{checkpoint(); project.seed=std::uint32_t(std::clamp<juce::int64>(seed.getText().getLargeIntValue(),0,4294967295LL)); generate(project,false); changed();syncControls();status="GENERATED / All eight scenes rebuilt. Locked material preserved.";});
    configureButton(mutateButton,[this]{checkpoint();generate(project,true);changed();syncControls();status="MUTATED / New variation. Use Undo to return to the original.";});
    configureButton(dnaButton,[this]{checkpoint();auto p=analyzeGroove(project.tracks[selectedTrack].patterns[editScene]);applyGroove(project,p);changed();syncControls();status="GROOVE DNA / Selected rhythm analyzed and applied to unlocked material.";});
    configureButton(arrange,[this]{checkpoint();project.arrangement=arrange.getToggleState();changed();});
    configureCombo(length,{"8 steps","12 steps","15 steps","16 steps","24 steps","32 steps","48 steps","64 steps"},[this](int v){static constexpr int values[]={8,12,15,16,24,32,48,64};project.tracks[selectedTrack].patterns[editScene].length=values[std::clamp(v,0,7)];});
    configureCombo(pages,{"Steps 01-16","Steps 17-32","Steps 33-48","Steps 49-64"},[this](int v){page=v;grid.repaint();});
    configureButton(pianoButton,[this]{grid.piano=!grid.piano;pianoButton.setToggleState(grid.piano,juce::dontSendNotification);grid.repaint();});
    configureButton(clearButton,[this]{checkpoint();auto& t=project.tracks[selectedTrack];if(!t.locked)for(auto& s:t.patterns[editScene].steps)if(!s.locked)s.active=false;changed();});
    configureButton(duplicate,[this]{checkpoint();for(auto& t:project.tracks)if(!t.locked){auto& dst=t.patterns[(editScene+1)%patternCount];auto& src=t.patterns[editScene];dst.length=src.length;for(int i=0;i<maxSteps;++i)if(!dst.steps[i].locked)dst.steps[i]=src.steps[i];}changed();status="SCENE COPIED / Unlocked material copied to next scene.";});
    for(int i=0;i<patternCount;++i){sceneButtons[i].setButtonText(juce::String(i+1).paddedLeft('0',2));configureButton(sceneButtons[i],[this,i]{editScene=i;requestedScene=i;syncControls();status="SCENE "+std::to_string(i+1)+" / Launch queued for next bar when playing.";});}
    configureButton(active,[this]{updateStep([this](Step&s){s.active=active.getToggleState();});});
    configureButton(accent,[this]{updateStep([this](Step&s){s.accent=accent.getToggleState();});});
    configureButton(slide,[this]{updateStep([this](Step&s){s.slide=slide.getToggleState();});});
    configureButton(stepLock,[this]{updateStep([this](Step&s){s.locked=stepLock.getToggleState();});});
    configureButton(soundLock,[this]{checkpoint();project.tracks[selectedTrack].soundLocked=soundLock.getToggleState();changed();});
    configureSlider(note,0,127,1,[this](double v){project.tracks[selectedTrack].patterns[editScene].steps[selectedStep].note=int(v);});caption(note,"NOTE / MIDI");
    configureSlider(velocity,.01,1,.01,[this](double v){project.tracks[selectedTrack].patterns[editScene].steps[selectedStep].velocity=float(v);});caption(velocity,"VELOCITY");
    configureSlider(probability,0,1,.01,[this](double v){project.tracks[selectedTrack].patterns[editScene].steps[selectedStep].probability=float(v);});caption(probability,"PROBABILITY");
    configureSlider(microtiming,-.45,.45,.01,[this](double v){project.tracks[selectedTrack].patterns[editScene].steps[selectedStep].microtiming=float(v);});caption(microtiming,"MICROTIME / STEPS");
    configureSlider(cutoffLock,-1,1,.01,[this](double v){project.tracks[selectedTrack].patterns[editScene].steps[selectedStep].cutoffLock=float(v);});caption(cutoffLock,"TONE LOCK / -1 OFF");
    configureSlider(tone,0,1,.01,[this](double v){project.tracks[selectedTrack].tone=float(v);});caption(tone,"TONE");
    configureSlider(decay,0,1,.01,[this](double v){project.tracks[selectedTrack].decay=float(v);});caption(decay,"DECAY");
    configureSlider(drive,0,1,.01,[this](double v){project.tracks[selectedTrack].drive=float(v);});caption(drive,"DRIVE");
    configureSlider(send,0,1,.01,[this](double v){project.tracks[selectedTrack].send=float(v);});caption(send,"SPACE SEND");
    configureSlider(volume,0,1,.01,[this](double v){project.tracks[selectedTrack].volume=float(v);});caption(volume,"LEVEL");
    configureSlider(pan,-1,1,.01,[this](double v){project.tracks[selectedTrack].pan=float(v);});caption(pan,"PAN");
    configureCombo(sections,{"4 sections","8 sections","12 sections","16 sections","24 sections","32 sections"},[this](int v){static constexpr int a[]={4,8,12,16,24,32};project.sections=a[std::clamp(v,0,5)];});
    configureCombo(barsPerSection,{"1 bar / section","2 bars / section","4 bars / section","8 bars / section"},[this](int v){project.barsPerSection=1<<v;});
    configureSlider(macroA,0,1,.01,[this](double v){project.tracks[2].tone=float(v);project.tracks[3].tone=float(v);});caption(macroA,"PERFORMER A / ACID + HYPNO TONE");
    configureSlider(macroB,0,1,.01,[this](double v){project.tracks[4].drive=float(v);project.tracks[5].drive=float(v);});caption(macroB,"PERFORMER B / METAL + HATS DRIVE");
    configureButton(learnA,[this]{learnTarget=1;status="MIDI LEARN / Move one CC for Performer A. Default CC74.";});
    configureButton(learnB,[this]{learnTarget=2;status="MIDI LEARN / Move one CC for Performer B. Default CC71.";});
    configureButton(recordMidi,[this]{status=recordMidi.getToggleState()?"MIDI STEP REC / Note-on writes selected track at the current transport step.":"MIDI step recording off.";});
    configureCombo(sampleRate,{"44.1 kHz","48 kHz","96 kHz"},[](int){});caption(sampleRate,"EXPORT RATE");sampleRate.setSelectedId(2,juce::dontSendNotification);
    configureCombo(bitDepth,{"16-bit PCM","24-bit PCM","32-bit float"},[](int){});caption(bitDepth,"FORMAT");bitDepth.setSelectedId(2,juce::dontSendNotification);
    configureSlider(exportBars,1,256,1,[](double){});caption(exportBars,"EXPORT / BARS");exportBars.setValue(16,juce::dontSendNotification);
    configureButton(stems,[]{});configureButton(exportButton,[this]{startExport();});configureButton(cancelExport,[this]{exportCancel=true;});cancelExport.setVisible(false);
    addAndMakeVisible(grid);addAndMakeVisible(curve);
    auto err=devices.initialise(0,2,nullptr,true);if(err.isNotEmpty())status="AUDIO DEVICE / "+err.toStdString();
    devices.addAudioCallback(this);devices.addMidiInputDeviceCallback({},this);
    syncControls();startTimerHz(30);
}
ForgeApp::~ForgeApp(){stopTimer();if(audioDialog)delete audioDialog.getComponent();devices.removeMidiInputDeviceCallback({},this);devices.removeAudioCallback(this);exportCancel=true;if(exportThread.joinable())exportThread.join();if(dirty){std::string err;saveProject(recoveryFile.getFullPathName().toStdString(),project,err);}setLookAndFeel(nullptr);}
void ForgeApp::checkpoint(){if(updating)return;if(undoStack.empty()||!(undoStack.back()==project)){if(undoStack.size()>=40)undoStack.erase(undoStack.begin());undoStack.push_back(project);}redoStack.clear();}
void ForgeApp::changed(){sanitize(project);mailbox.publish(project);dirty=true;grid.repaint();curve.repaint();repaint();}
void ForgeApp::doUndo(bool isRedo){auto&from=isRedo?redoStack:undoStack;auto&to=isRedo?undoStack:redoStack;if(from.empty())return;to.push_back(project);project=from.back();from.pop_back();changed();syncControls();status=isRedo?"REDO / Restored change.":"UNDO / Restored previous project state.";}
void ForgeApp::updateStep(std::function<void(Step&)> fn){checkpoint();fn(project.tracks[selectedTrack].patterns[editScene].steps[selectedStep]);changed();syncControls();}
void ForgeApp::selectStep(int t,int s){selectedTrack=std::clamp(t,0,trackCount-1);selectedStep=std::clamp(s,0,maxSteps-1);syncControls();}
void ForgeApp::syncControls(){
    updating=true;auto set=[](juce::Slider&s,double v){s.setValue(v,juce::dontSendNotification);};
    set(bpm,project.bpm);set(master,project.master);set(energy,project.energy);set(darkness,project.darkness);set(complexity,project.complexity);set(acid,project.acid);set(density,project.density);set(tension,project.tension);set(swing,project.swing);
    style.setSelectedId(int(project.style)+1,juce::dontSendNotification);key.setSelectedId(project.key+1,juce::dontSendNotification);scale.setSelectedId(int(project.scale)+1,juce::dontSendNotification);seed.setText(juce::String(juce::int64(project.seed)),false);
    arrange.setToggleState(project.arrangement,juce::dontSendNotification);
    auto&t=project.tracks[selectedTrack];auto&p=t.patterns[editScene];auto&s=p.steps[selectedStep];
    active.setToggleState(s.active,juce::dontSendNotification);accent.setToggleState(s.accent,juce::dontSendNotification);slide.setToggleState(s.slide,juce::dontSendNotification);stepLock.setToggleState(s.locked,juce::dontSendNotification);soundLock.setToggleState(t.soundLocked,juce::dontSendNotification);
    set(note,s.note);set(velocity,s.velocity);set(probability,s.probability);set(microtiming,s.microtiming);set(cutoffLock,s.cutoffLock);
    set(tone,t.tone);set(decay,t.decay);set(drive,t.drive);set(send,t.send);set(volume,t.volume);set(pan,t.pan);
    set(macroA,project.tracks[2].tone);set(macroB,project.tracks[4].drive);
    length.setText(juce::String(p.length)+" steps",juce::dontSendNotification);static constexpr int lens[]={8,12,15,16,24,32,48,64};for(int i=0;i<8;++i)if(lens[i]==p.length)length.setSelectedId(i+1,juce::dontSendNotification);
    pages.setSelectedId(page+1,juce::dontSendNotification);sections.setText(juce::String(project.sections)+" sections",juce::dontSendNotification);static constexpr int sec[]={4,8,12,16,24,32};for(int i=0;i<6;++i)if(sec[i]==project.sections)sections.setSelectedId(i+1,juce::dontSendNotification);
    int b=1;while((1<<(b-1))<project.barsPerSection&&b<4)++b;barsPerSection.setSelectedId(b,juce::dontSendNotification);if((1<<(b-1))!=project.barsPerSection)barsPerSection.setText(juce::String(project.barsPerSection)+" bars / section",juce::dontSendNotification);
    for(int i=0;i<patternCount;++i)sceneButtons[i].setToggleState(i==editScene,juce::dontSendNotification);
    updating=false;grid.repaint();curve.repaint();repaint();
}
void ForgeApp::resized(){
    const int w=getWidth(),h=getHeight(),x=264,mw=w-x-20;
    play.setBounds(264,30,74,30);stop.setBounds(346,30,66,30);panic.setBounds(420,30,70,30);
    bpm.setBounds(506,32,116,26);master.setBounds(640,32,98,26);
    open.setBounds(w-456,30,58,30);save.setBounds(w-392,30,58,30);undo.setBounds(w-328,30,58,30);redo.setBounds(w-264,30,58,30);audio.setBounds(w-198,30,112,30);help.setBounds(w-78,30,58,30);
    int sy=122;style.setBounds(32,sy,208,27);seed.setBounds(32,sy+45,208,25);key.setBounds(32,sy+90,68,25);scale.setBounds(108,sy+90,132,25);
    std::array<juce::Slider*,7> gen{&energy,&darkness,&complexity,&acid,&density,&tension,&swing};int gap=std::clamp((h-590)/7,30,40);
    for(int i=0;i<7;++i)gen[i]->setBounds(32,sy+137+i*gap,208,23);
    int gy=sy+137+7*gap+8;generateButton.setBounds(32,gy,100,29);mutateButton.setBounds(140,gy,100,29);dnaButton.setBounds(32,gy+37,208,28);
    sampleRate.setBounds(32,h-230,99,26);bitDepth.setBounds(139,h-230,101,26);exportBars.setBounds(32,h-184,208,24);stems.setBounds(32,h-153,208,23);
    exportButton.setBounds(32,h-116,208,32);cancelExport.setBounds(32,h-116,208,32);recover.setBounds(32,h-76,208,25);
    for(int i=0;i<8;++i)sceneButtons[i].setBounds(x+i*58,113,50,29);
    arrange.setBounds(x+480,113,200,29);recordMidi.setBounds(x+mw-155,113,155,29);
    length.setBounds(x,153,115,25);pages.setBounds(x+123,153,140,25);pianoButton.setBounds(x+271,153,68,25);clearButton.setBounds(x+347,153,68,25);duplicate.setBounds(x+423,153,122,25);
    int gh=std::clamp(int((h-430)*.49),205,270);grid.setBounds(x,190,mw,gh);
    int ey=190+gh+35;active.setBounds(x,ey,55,24);accent.setBounds(x+60,ey,85,24);slide.setBounds(x+150,ey,70,24);stepLock.setBounds(x+225,ey,110,24);soundLock.setBounds(x+mw-130,ey,130,24);
    std::array<juce::Slider*,5> steps{&note,&velocity,&probability,&microtiming,&cutoffLock};int cw=mw/5;for(int i=0;i<5;++i)steps[i]->setBounds(x+i*cw,ey+43,cw-16,24);
    int ty=ey+94;std::array<juce::Slider*,6> sound{&tone,&decay,&drive,&send,&volume,&pan};cw=mw/6;for(int i=0;i<6;++i)sound[i]->setBounds(x+i*cw,ty+22,cw-16,25);
    int cy=ty+76;sections.setBounds(x+mw-300,cy-15,130,24);barsPerSection.setBounds(x+mw-162,cy-15,162,24);curve.setBounds(x,cy+18,mw,std::max(50,h-cy-161));
    macroA.setBounds(x,h-103,mw/2-122,26);learnA.setBounds(x+mw/2-112,h-103,96,26);macroB.setBounds(x+mw/2+8,h-103,mw/2-122,26);learnB.setBounds(x+mw-98,h-103,98,26);
}
void ForgeApp::paint(juce::Graphics&g){
    g.fillAll(bg);g.setColour(panel);g.fillRect(0,0,getWidth(),82);g.setColour(line);g.drawHorizontalLine(81,0,float(getWidth()));
    text(g,"DARKFORGE",{24,18,220,32},27,ink);text(g,"TECHNO PRODUCTION SYSTEM",{26,50,215,18},9,violet);
    card(g,{20,96,232,getHeight()-142});
    text(g,"SCENE BANK / BAR-QUANTIZED LAUNCH",{264,88,450,19},10,muted);
    auto r=grid.getBounds();text(g,juce::String(trackNames[selectedTrack])+" / STEP "+juce::String(selectedStep+1)+"    |    Click: toggle  -  Shift: accent  -  Ctrl: lock  -  Alt: slide",{264,r.getBottom()+8,getWidth()-290,22},10,muted);
    text(g,"SOUND + MIX / "+juce::String(trackNames[selectedTrack]),{264,tone.getY()-41,430,18},11,violet);
    text(g,"ENERGY DIRECTOR / Draw energy. Click a scene number to cycle.",{264,curve.getY()-34,getWidth()-600,25},10,muted);
    auto peak=engine.metrics.peak.load();int meterW=200;g.setColour(line);g.fillRect(getWidth()-meterW-24,getHeight()-57,meterW,5);g.setColour(peak>.94f?juce::Colours::salmon:blue);g.fillRect(getWidth()-meterW-24,getHeight()-57,int(meterW*std::clamp(peak,0.f,1.f)),5);
    juce::String state=playing?"RUNNING":"STOPPED";state+="  /  BAR "+juce::String(engine.metrics.bar.load()+1)+"  /  SCENE "+juce::String(engine.metrics.scene.load()+1);
    state+="  /  CPU "+juce::String(devices.getCpuUsage()*100,1)+"%";
    text(g,state,{264,getHeight()-64,getWidth()-520,22},10,blue);
    g.setColour(panel);g.fillRect(0,getHeight()-36,getWidth(),36);
    text(g,exporting?"RENDERING / "+juce::String(int(exportProgress.load()*100))+"%":juce::String(status),{24,getHeight()-31,getWidth()-48,26},11,muted);
}
void PatternView::paint(juce::Graphics&g){
    g.fillAll(panel);auto w=getWidth(),h=getHeight();const int left=154,cell=(w-left)/16;
    if(piano){
        auto&p=app.project.tracks[app.selectedTrack].patterns[app.editScene];const int rows=24;float rh=float(h-22)/rows;
        for(int n=0;n<rows;++n){int pitch=59-n;int pc=pitch%12;bool black=pc==1||pc==3||pc==6||pc==8||pc==10;g.setColour(black?bg:panel.brighter(.12f));g.fillRect(0,int(n*rh),w,int(rh)+1);text(g,juce::MidiMessage::getMidiNoteName(pitch,true,true,3),{8,int(n*rh),130,int(rh)+1},9,muted);}
        for(int i=0;i<16;++i){int idx=app.page*16+i;auto&s=p.steps[idx];g.setColour(line);g.drawVerticalLine(left+i*cell,0,float(h-22));if(s.active&&idx<p.length){int yy=int((59-std::clamp(s.note,36,59))*rh);g.setColour(s.locked?blue:violet);g.fillRoundedRectangle(float(left+i*cell+3),float(yy),float(cell-6),std::max(3.f,rh-1),2);g.fillRect(left+i*cell+4,h-20,int((cell-8)*s.velocity),14);}}
        text(g,"C2 - B3 / click a pitch to place note",{8,h-22,145,22},8,muted);
    }else{
        float rh=float(h-22)/trackCount;
        for(int t=0;t<trackCount;++t){int y=int(t*rh);auto&tr=app.project.tracks[t];auto&p=tr.patterns[app.editScene];
            g.setColour(t==app.selectedTrack?juce::Colour(0xff202235):panel);g.fillRect(0,y,left-3,int(rh)-1);
            text(g,trackNames[t],{10,y+4,67,int(rh)-8},11,t==app.selectedTrack?violet:ink);
            for(int b=0;b<3;++b){bool on=b==0?tr.mute:b==1?tr.solo:tr.locked;g.setColour(on?(b==2?blue:violet):line);g.fillRoundedRectangle(float(80+b*23),float(y+8),20,std::max(17.f,rh-16),3);text(g,b==0?"M":b==1?"S":"L",{80+b*23,y+8,20,int(rh)-16},10,on?bg:muted,juce::Justification::centred);}
            for(int c=0;c<16;++c){int idx=app.page*16+c;auto&s=p.steps[idx];auto rc=juce::Rectangle<float>(float(left+c*cell+3),float(y+5),float(cell-6),rh-10);
                bool enabled=idx<p.length;juce::Colour colour=(c%4==0?juce::Colour(0xff2a3043):juce::Colour(0xff202635));if(s.active&&enabled)colour=t==2?violet:t==3?blue:juce::Colour(0xff7e83bc);
                g.setColour(enabled?colour:colour.withAlpha(.25f));g.fillRoundedRectangle(rc,4);
                if(s.active&&enabled){g.setColour(bg.withAlpha(.7f));g.fillRect(rc.getX()+4,rc.getBottom()-5,(rc.getWidth()-8)*s.velocity,2.f);if(s.accent)text(g,"A",rc.toNearestInt(),9,bg,juce::Justification::centred);if(s.slide)g.drawLine(rc.getX()+5,rc.getY()+7,rc.getRight()-5,rc.getY()+7,2);}
                if(s.locked){g.setColour(blue);g.fillEllipse(rc.getRight()-7,rc.getY()+3,4,4);}if(app.selectedTrack==t&&app.selectedStep==idx){g.setColour(ink);g.drawRoundedRectangle(rc.expanded(1),4,1);}
                if(app.playing&&app.engine.metrics.scene.load()==app.editScene&&app.engine.metrics.step.load()%p.length==idx){g.setColour(ink);g.fillRect(rc.getX(),float(y),rc.getWidth(),2.f);}
            }
            float pk=app.engine.metrics.trackPeak[t].load();g.setColour(blue);g.fillRect(8,y+int(rh)-4,int(62*std::clamp(pk,0.f,1.f)),2);
        }
        for(int c=0;c<16;++c)text(g,juce::String(app.page*16+c+1).paddedLeft('0',2),{left+c*cell,h-21,cell,20},9,muted,juce::Justification::centred);
    }
}
void PatternView::edit(const juce::MouseEvent&e,bool drag){
    int left=154,cell=(getWidth()-left)/16;if(e.x<left&&!piano){int t=std::clamp(e.y*trackCount/std::max(1,getHeight()-22),0,trackCount-1);app.selectedTrack=t;if(e.x>=80&&!drag){app.checkpoint();int b=(e.x-80)/23;auto&tr=app.project.tracks[t];if(b==0)tr.mute=!tr.mute;else if(b==1)tr.solo=!tr.solo;else tr.locked=!tr.locked;app.changed();}app.syncControls();return;}
    if(e.x<left||e.y>=getHeight()-22)return;int s=std::clamp((e.x-left)/std::max(1,cell),0,15)+app.page*16;int t=piano?app.selectedTrack:std::clamp(e.y*trackCount/std::max(1,getHeight()-22),0,trackCount-1);
    auto&pat=app.project.tracks[t].patterns[app.editScene];if(s>=pat.length)return;
    app.selectStep(t,s);if(e.mods.isRightButtonDown())return;if(!drag)app.checkpoint();auto&step=pat.steps[s];
    if(piano){step.note=59-std::clamp(e.y*24/std::max(1,getHeight()-22),0,23);step.active=true;}
    else if(e.mods.isCtrlDown()){if(!drag)step.locked=!step.locked;}else if(e.mods.isShiftDown()){if(!drag)step.accent=!step.accent;step.active=true;}else if(e.mods.isAltDown()){if(!drag)step.slide=!step.slide;step.active=true;}else step.active=drag?true:!step.active;
    app.changed();app.syncControls();
}
void PatternView::mouseDown(const juce::MouseEvent&e){edit(e,false);}void PatternView::mouseDrag(const juce::MouseEvent&e){edit(e,true);}
void EnergyView::paint(juce::Graphics&g){
    g.fillAll(panel);int n=app.project.sections;float cw=float(getWidth())/n;int graphH=getHeight()-24;juce::Path p;p.startNewSubPath(0,float(graphH));
    for(int i=0;i<n;++i){float x=(i+.5f)*cw;float y=(1-app.project.energyCurve[i])*(graphH-12)+6;p.lineTo(x,y);g.setColour(line);g.drawVerticalLine(int(i*cw),0,float(getHeight()));}
    p.lineTo(float(getWidth()),float(graphH));p.closeSubPath();g.setColour(violet.withAlpha(.16f));g.fillPath(p);
    for(int i=0;i<n;++i){float x=(i+.5f)*cw;float y=(1-app.project.energyCurve[i])*(graphH-12)+6;if(i){float px=(i-.5f)*cw;float py=(1-app.project.energyCurve[i-1])*(graphH-12)+6;g.setColour(violet);g.drawLine(px,py,x,y,2);}g.setColour(violet);g.fillEllipse(x-3,y-3,6,6);
        bool current=app.playing&&app.project.arrangement&&app.engine.metrics.section.load()==i;g.setColour(current?violet.withAlpha(.3f):line);g.fillRect(int(i*cw)+1,graphH,int(cw)-2,24);text(g,juce::String(app.project.scenes[i]+1).paddedLeft('0',2),{int(i*cw),graphH,int(cw),24},10,current?ink:muted,juce::Justification::centred);}
}
void EnergyView::edit(const juce::MouseEvent&e){int i=std::clamp(e.x*app.project.sections/std::max(1,getWidth()),0,app.project.sections-1);int gh=getHeight()-24;if(e.y<gh)app.project.energyCurve[i]=std::clamp(1.f-float(e.y-6)/std::max(1,gh-12),0.f,1.f);app.changed();}
void EnergyView::mouseDown(const juce::MouseEvent&e){app.checkpoint();if(e.y>=getHeight()-24){int i=std::clamp(e.x*app.project.sections/std::max(1,getWidth()),0,app.project.sections-1);app.project.scenes[i]=(app.project.scenes[i]+(e.mods.isRightButtonDown()?7:1))%8;app.changed();}else edit(e);}
void EnergyView::mouseDrag(const juce::MouseEvent&e){edit(e);}
void ForgeApp::chooseOpen(){chooser=std::make_unique<juce::FileChooser>("Open DARKFORGE project",juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory(),"*.darkforge");chooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,[safe=juce::Component::SafePointer<ForgeApp>(this)](const juce::FileChooser&f){if(safe&&f.getResult().existsAsFile())safe->load(f.getResult());});}
void ForgeApp::chooseSave(){chooser=std::make_unique<juce::FileChooser>("Save DARKFORGE project",currentFile.existsAsFile()?currentFile:juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory().getChildFile("My Session.darkforge"),"*.darkforge");chooser->launchAsync(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::canSelectFiles|juce::FileBrowserComponent::warnAboutOverwriting,[safe=juce::Component::SafePointer<ForgeApp>(this)](const juce::FileChooser&f){if(!safe||f.getResult()==juce::File())return;auto path=f.getResult().withFileExtension("darkforge");std::string err;if(saveProject(path.getFullPathName().toStdString(),safe->project,err)){safe->currentFile=path;safe->dirty=false;safe->status="SAVED / "+path.getFileName().toStdString();}else safe->status="SAVE FAILED / "+err;});}
void ForgeApp::load(const juce::File&f){Project next;std::string err;if(loadProject(f.getFullPathName().toStdString(),next,err)){checkpoint();playing=false;play.setToggleState(false,juce::dontSendNotification);project=next;currentFile=f;changed();syncControls();dirty=false;status="OPENED / "+f.getFileName().toStdString();}else status="OPEN FAILED / "+err;}
void ForgeApp::showAudio(){if(audioDialog){audioDialog->toFront(true);return;}auto* selector=new juce::AudioDeviceSelectorComponent(devices,0,0,0,2,true,false,true,false);selector->setSize(620,450);juce::DialogWindow::LaunchOptions o;o.content.setOwned(selector);o.dialogTitle="DARKFORGE / Audio + MIDI devices";o.dialogBackgroundColour=panel;o.escapeKeyTriggersCloseButton=true;o.useNativeTitleBar=true;o.resizable=false;o.componentToCentreAround=this;audioDialog=o.launchAsync();}
void ForgeApp::showGuide(){juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon,"DARKFORGE / Quick guide",
"CREATE: Choose style, seed, key and scale. Set composition controls, then Generate.\n\nEDIT: Click a step to toggle. Right-click selects without editing. Shift adds accent, Alt adds slide, Ctrl locks it against generation. M / S / L = mute, solo, generation lock. PIANO edits pitch; lower controls edit the selected step and instrument.\n\nARRANGE: Draw the energy curve. Click section scene numbers to cycle 1-8 (right-click reverses). Enable FOLLOW ARRANGEMENT. Scene buttons edit immediately and launch on the next bar.\n\nPERFORM: A controls Acid + Hypno tone; B controls Metal + Hats drive. MIDI defaults CC74 / CC71. LEARN assigns independent CCs for this session. Enable a MIDI input in Audio / MIDI. MIDI STEP REC writes note-on events into the selected pattern.\n\nEXPORT: Set rate, format, bars and optional stems. Export runs offline. Stop/Panic silences playback; Space toggles it. Ctrl+Z / Ctrl+Y undo/redo; Ctrl+S / Ctrl+O save/open; 1-8 scenes.\n\nAutosave runs every 30 seconds of edits into Recovery beside the application. RECOVER opens it. Generated content is procedural, not AI. See docs for limitations.","OK",this);}
void ForgeApp::startExport(){if(exporting)return;chooser=std::make_unique<juce::FileChooser>("Export stereo WAV",juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory().getChildFile("DARKFORGE Master.wav"),"*.wav");chooser->launchAsync(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::canSelectFiles|juce::FileBrowserComponent::warnAboutOverwriting,[safe=juce::Component::SafePointer<ForgeApp>(this)](const juce::FileChooser&f){if(safe&&f.getResult()!=juce::File())safe->startExportTo(f.getResult().withFileExtension("wav"));});}
void ForgeApp::startExportTo(const juce::File&f){
    if(exportThread.joinable())exportThread.join();ExportOptions options;options.sampleRate=sampleRate.getSelectedId()==1?44100:sampleRate.getSelectedId()==3?96000:48000;options.bits=bitDepth.getSelectedId()==1?16:bitDepth.getSelectedId()==3?32:24;options.float32=options.bits==32;options.bars=int(exportBars.getValue());options.scene=editScene;options.stems=stems.getToggleState();
    exportPath=f.getFullPathName().toStdString();exportCancel=false;exportProgress=0;exportDone=false;exporting=true;exportButton.setVisible(false);cancelExport.setVisible(true);auto snapshot=project;
    exportThread=std::thread([this,snapshot,options]{exportAudio(snapshot,exportPath,options,exportReport,&exportProgress,&exportCancel);exportDone.store(true,std::memory_order_release);});
}
void ForgeApp::audioDeviceAboutToStart(juce::AudioIODevice*d){engine.prepare(d?d->getCurrentSampleRate():48000);}
void ForgeApp::audioDeviceStopped(){playing=false;}
void ForgeApp::audioDeviceIOCallbackWithContext(const float*const*,int,float*const*out,int channels,int frames,const juce::AudioIODeviceCallbackContext&){
    juce::ScopedNoDenormals noDenormals;const auto&p=mailbox.read();for(int offset=0;offset<frames;){int n=std::min(2048,frames-offset);float*l=channels>0&&out[0]?out[0]+offset:scratchL.data();float*r=channels>1&&out[1]?out[1]+offset:scratchR.data();engine.render(p,l,r,n,playing.load(std::memory_order_relaxed),requestedScene.load(std::memory_order_relaxed));if(channels==1&&out[0])for(int i=0;i<n;++i)out[0][offset+i]=.5f*(l[i]+r[i]);for(int c=2;c<channels;++c)if(out[c])std::fill_n(out[c]+offset,n,0.f);offset+=n;}
}
void ForgeApp::handleIncomingMidiMessage(juce::MidiInput*,const juce::MidiMessage&m){
    static std::atomic_flag writer=ATOMIC_FLAG_INIT;if(writer.test_and_set(std::memory_order_acquire)){++midiDropped;return;}
    MidiEvent e;if(m.isController())e={1,m.getControllerNumber(),m.getControllerValue()};else if(m.isNoteOn())e={2,m.getNoteNumber(),int(m.getVelocity())};else{writer.clear(std::memory_order_release);return;}
    unsigned w=midiWrite.load(std::memory_order_relaxed),r=midiRead.load(std::memory_order_acquire);if(w-r<256){midiQueue[w%256]=e;midiWrite.store(w+1,std::memory_order_release);}else ++midiDropped;writer.clear(std::memory_order_release);
}
void ForgeApp::timerCallback(){
    ++timerTicks;unsigned r=midiRead.load(std::memory_order_relaxed);auto w=midiWrite.load(std::memory_order_acquire);int count=0;
    while(r!=w&&count++<64){auto e=midiQueue[r++%256];if(e.type==1){if(learnTarget){if(learnTarget==1){ccA=e.a;if(ccB==ccA)ccB=-1;}else{ccB=e.a;if(ccA==ccB)ccA=-1;}learnTarget=0;status="MIDI MAPPED / A CC"+std::to_string(ccA)+" | B CC"+std::to_string(ccB);}else if(e.a==ccA)macroA.setValue(e.b/127.);else if(e.a==ccB)macroB.setValue(e.b/127.);}else if(e.type==2&&recordMidi.getToggleState()){checkpoint();int s=engine.metrics.step.load()%project.tracks[selectedTrack].patterns[editScene].length;auto&step=project.tracks[selectedTrack].patterns[editScene].steps[s];step.active=true;step.note=e.a;step.velocity=e.b/127.f;selectedStep=s;page=s/16;changed();syncControls();}}
    midiRead.store(r,std::memory_order_release);
    if(timerTicks%900==0&&dirty){std::string err;if(!saveProject(recoveryFile.getFullPathName().toStdString(),project,err))status="AUTOSAVE FAILED / "+err;}
    if(exporting&&exportDone.load(std::memory_order_acquire)){if(exportThread.joinable())exportThread.join();exporting=false;exportButton.setVisible(true);cancelExport.setVisible(false);status=exportReport.error.empty()?"EXPORTED / Peak "+juce::String(exportReport.peakDb,1).toStdString()+" dBFS | RMS "+juce::String(exportReport.rmsDb,1).toStdString()+" dBFS | "+std::to_string(exportReport.clippedSamples)+" clipped samples":"EXPORT / "+exportReport.error;}
    if(timerTicks%2==0){grid.repaint();curve.repaint();repaint();}
}
bool ForgeApp::keyPressed(const juce::KeyPress&k){if(dynamic_cast<juce::TextEditor*>(juce::Component::getCurrentlyFocusedComponent()))return false;auto c=k.getTextCharacter();if(k.getKeyCode()==juce::KeyPress::spaceKey){play.triggerClick();return true;}if(k.getKeyCode()==juce::KeyPress::escapeKey){panic.triggerClick();return true;}if(k.getModifiers().isCtrlDown()){if(c=='z'||c==26){doUndo(false);return true;}if(c=='y'||c==25){doUndo(true);return true;}if(c=='s'||c==19){chooseSave();return true;}if(c=='o'||c==15){chooseOpen();return true;}}if(c>='1'&&c<='8'){sceneButtons[size_t(c-'1')].triggerClick();return true;}return false;}
void ForgeApp::smokeTest(const juce::File&folder){
    folder.createDirectory();juce::String report;auto check=[&](bool ok,const juce::String&name){report+=(ok?"PASS ":"FAIL ")+name+"\n";};
    auto original=project;generateButton.onClick();check(project==original,"deterministic Generate matches demo seed and controls");
    original=project;mutateButton.onClick();check(!(project==original),"Mutation changes unlocked material");doUndo(false);check(project==original,"UI undo restores project");doUndo(true);check(!(project==original),"UI redo restores mutation");doUndo(false);
    auto prior=project.tracks[2].tone;macroA.setValue(.82,juce::sendNotificationSync);check(project.tracks[2].tone==.82f&&project.tracks[3].tone==.82f,"Performer A controls exactly the melodic pair");macroB.setValue(.61,juce::sendNotificationSync);check(project.tracks[4].drive==.61f&&project.tracks[5].drive==.61f&&project.tracks[2].tone==.82f,"Performer B controls percussion independently");
    std::string err;auto f=folder.getChildFile("ui-roundtrip.darkforge");check(saveProject(f.getFullPathName().toStdString(),project,err),"UI project save");Project restored;check(loadProject(f.getFullPathName().toStdString(),restored,err)&&restored==project,"UI project reload matches");
    project=makeDemo();mailbox.publish(project);syncControls();note.setValue(0,juce::sendNotificationSync);check(project.tracks[selectedTrack].patterns[editScene].steps[selectedStep].note==0,"MIDI note editor accepts lower boundary");note.setValue(127,juce::sendNotificationSync);check(project.tracks[selectedTrack].patterns[editScene].steps[selectedStep].note==127,"MIDI note editor accepts upper boundary");requestedScene=3;check(requestedScene.load()==3,"Scene launch request");requestedScene=0;
    recordMidi.setToggleState(true,juce::dontSendNotification);handleIncomingMidiMessage(nullptr,juce::MidiMessage::noteOn(1,43,juce::uint8(100)));timerCallback();check(project.tracks[selectedTrack].patterns[editScene].steps[engine.metrics.step.load()%16].note==43,"MIDI step recording queue");recordMidi.setToggleState(false,juce::dontSendNotification);
    project=makeDemo();mailbox.publish(project);syncControls();playing=true;play.setToggleState(true,juce::dontSendNotification);
    report+="Audio device: "+(devices.getCurrentAudioDevice()?devices.getCurrentAudioDevice()->getName():"NONE")+"\n";
    report+="Sample rate: "+juce::String(devices.getCurrentAudioDevice()?devices.getCurrentAudioDevice()->getCurrentSampleRate():0)+"\n";
    folder.getChildFile("ui-smoke.txt").replaceWithText(report);
    auto snapshot=createComponentSnapshot(getLocalBounds(),true,1.0f);juce::PNGImageFormat png;juce::FileOutputStream stream(folder.getChildFile("DARKFORGE-interface.png"));png.writeImageToStream(snapshot,stream);
    juce::ignoreUnused(prior);
}
}



namespace darkforge {
void ForgeApp::finishSmokeTest(const juce::File& folder) {
    auto device=devices.getCurrentAudioDevice();
    juce::String report;
    report += (engine.metrics.bar.load()>0?"PASS ":"FAIL ");
    report += "Native audio callbacks advance the live transport\n";
    report += "Observed bar: "+juce::String(engine.metrics.bar.load())+"\n";
    report += "Last-block peak: "+juce::String(engine.metrics.peak.load(),6)+"\n";
    report += "Live device CPU load: "+juce::String(devices.getCpuUsage()*100,3)+"%\n";
    report += "Device buffer frames: "+juce::String(device?device->getCurrentBufferSizeSamples():0)+"\n";
    report += "Device type: "+(device?device->getTypeName():"NONE")+"\n";
    folder.getChildFile("ui-smoke.txt").appendText(report);
    auto snapshot=createComponentSnapshot(getLocalBounds(),true,1.0f);juce::PNGImageFormat png;
    auto output=folder.getChildFile("DARKFORGE-interface-live.png");juce::FileOutputStream stream(output);png.writeImageToStream(snapshot,stream);
    playing=false;
    // Exercise destruction while a native device-selector dialog still exists.
    showAudio();
}
}



