#pragma once
#include "App.g.h"
namespace XboxQA {
    ref class App sealed {
    public:
        App();
    protected:
        virtual void OnLaunched(Windows::ApplicationModel::Activation::LaunchActivatedEventArgs^ e) override;
    private:
        Windows::UI::Xaml::Controls::TextBlock^ status_;
        Windows::UI::Xaml::Controls::TextBlock^ resources_;
        Windows::UI::Xaml::Controls::TextBlock^ logs_;
        Windows::UI::Xaml::Controls::ScrollViewer^ scroll_;
        Windows::UI::Xaml::Controls::ComboBox^ duration_;
        Windows::UI::Xaml::Controls::ComboBox^ workers_;
        Windows::UI::Xaml::Controls::ComboBox^ size_;
        Windows::UI::Xaml::Controls::ComboBox^ reads_;
        Windows::UI::Xaml::Controls::ComboBox^ pulseMode_;
        Windows::UI::Xaml::Controls::ComboBox^ pulseHigh_;
        Windows::UI::Xaml::Controls::ComboBox^ pulseLow_;
        Windows::UI::Xaml::Controls::StackPanel^ actions_;
        Windows::UI::Xaml::Controls::StackPanel^ home_, individual_, advanced_;
        Windows::UI::Xaml::Controls::ComboBox^ profile_, highLevel_, lowLevel_, ramSize_;
        Windows::UI::Xaml::Controls::TextBox^ monitorIp_, customHigh_, customLow_;
        Windows::UI::Xaml::Controls::CheckBox^ detailed_;
        Windows::UI::Xaml::Controls::TextBlock^ stage_;
        void showPage(unsigned page);
        Windows::UI::Xaml::Controls::Button^ stop_;
        Windows::UI::Xaml::DispatcherTimer^ timer_;
        Windows::System::Display::DisplayRequest^ display_;
        bool displayActive_=false;
        bool initialized_=false;
        bool previousGame_=false;
        void start(Platform::String^ test);
        void tick(Platform::Object^ sender, Platform::Object^ args);
        void suspend(Platform::Object^ sender, Windows::ApplicationModel::SuspendingEventArgs^ args);
        void visibility(Platform::Object^ sender,Windows::UI::Core::VisibilityChangedEventArgs^ args);
    };
}
