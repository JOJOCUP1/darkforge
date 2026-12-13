#include "App.h"
class DarkforgeApplication final : public juce::JUCEApplication {
public:
    const juce::String getApplicationName() override { return "DARKFORGE"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }
    bool moreThanOneInstanceAllowed() override { return false; }
    class Window final : public juce::DocumentWindow {
    public:
        Window():DocumentWindow("DARKFORGE / Techno Production System",juce::Colour(0xff0b0d12),allButtons){
            setUsingNativeTitleBar(true);setContentOwned(new darkforge::ForgeApp(),true);setResizable(true,false);setResizeLimits(1200,850,2400,1600);
            auto area=juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea;
            centreWithSize(std::min(1440,area.getWidth()-32),std::min(960,area.getHeight()-48));setVisible(true);
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };
    void initialise(const juce::String&args) override {
        window=std::make_unique<Window>();
        auto tokens=juce::StringArray::fromTokens(args,true);tokens.removeEmptyStrings();
        if(tokens.size()>=2&&tokens[0]=="--smoke-ui"){
            auto folder=juce::File(tokens[1].unquoted());juce::Timer::callAfterDelay(1200,[this,folder]{if(window)static_cast<darkforge::ForgeApp*>(window->getContentComponent())->smokeTest(folder);});
            juce::Timer::callAfterDelay(4500,[this,folder]{if(window){auto*app=static_cast<darkforge::ForgeApp*>(window->getContentComponent());app->finishSmokeTest(folder);}quit();});
        }
    }
    void shutdown() override {window.reset();}
    void systemRequestedQuit() override {quit();}
    void anotherInstanceStarted(const juce::String&) override {if(window)window->toFront(true);}
private:std::unique_ptr<Window> window;
};
START_JUCE_APPLICATION(DarkforgeApplication)

