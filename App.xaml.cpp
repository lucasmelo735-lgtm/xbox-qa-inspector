#define NOMINMAX
#include <windows.h>
#include <expandedresources.h>
#include <string>
#include <thread>
#include <memory>
#include <algorithm>
#include <initializer_list>
#include <cwchar>
#include "App.xaml.h"
#include "src/engine.h"
using namespace Platform;
using namespace Windows::ApplicationModel;
using namespace Windows::ApplicationModel::Activation;
using namespace Windows::Storage;
using namespace Windows::System;
using namespace Windows::System::Display;
using namespace Windows::UI;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Controls;
using namespace Windows::UI::Xaml::Media;
using namespace XboxQA;
namespace {
std::shared_ptr<qa::State> state=std::make_shared<qa::State>();
constexpr unsigned long long MiB=1024ull*1024ull;
String^ str(const std::wstring& s){return ref new String(s.c_str());}
String^ from_utf8(const std::string& s){if(s.empty())return L"";int n=MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),nullptr,0);if(!n)return L"Log indisponivel";std::wstring b(n,L'\0');MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),&b[0],n);return str(b);}
TextBlock^ label(String^ s,double size,bool wrap=true){auto t=ref new TextBlock();t->Text=s;t->FontSize=size;if(wrap)t->TextWrapping=TextWrapping::Wrap;return t;}
ComboBox^ selector(StackPanel^ parent,String^ title,std::initializer_list<const wchar_t*> items,int selected){auto group=ref new StackPanel();group->Margin=Thickness(0,0,18,0);group->Children->Append(label(title,15));auto c=ref new ComboBox();for(auto item:items)c->Items->Append(ref new String(item));c->SelectedIndex=selected;c->MinWidth=135;group->Children->Append(c);parent->Children->Append(group);return c;}
bool game_mode(){BOOL expanded=FALSE;return SUCCEEDED(HasExpandedResources(&expanded))&&expanded;}
unsigned exclusive_count(){ULONG n=0;return SUCCEEDED(GetExpandedResourceExclusiveCpuCount(&n))?n:0;}
unsigned parse_ms(String^ t,unsigned fallback){if(!t||t->IsEmpty())return fallback;wchar_t* tail=nullptr;unsigned long n=std::wcstoul(t->Data(),&tail,10);return tail&&*tail==0&&n>=50&&n<=60000?unsigned(n):fallback;}
unsigned logical_count(){SYSTEM_INFO i{};GetNativeSystemInfo(&i);return std::max(1u,unsigned(i.dwNumberOfProcessors));}
}
App::App(){InitializeComponent();Suspending+=ref new SuspendingEventHandler(this,&App::suspend);}
void App::OnLaunched(LaunchActivatedEventArgs^){
    if(initialized_){Window::Current->Activate();return;}
    initialized_=true;state->local=ApplicationData::Current->LocalFolder->Path->Data();state->installed=Package::Current->InstalledLocation->Path->Data();state->load();
    auto root=ref new Grid();root->Background=ref new SolidColorBrush(ColorHelper::FromArgb(255,14,20,28));root->Margin=Thickness(42,28,42,24);
    auto topRow=ref new RowDefinition();topRow->Height=GridLengthHelper::FromValueAndType(1,GridUnitType::Auto);root->RowDefinitions->Append(topRow);auto logRow=ref new RowDefinition();logRow->Height=GridLengthHelper::FromValueAndType(1,GridUnitType::Star);root->RowDefinitions->Append(logRow);
    auto top=ref new StackPanel();Grid::SetRow(top,0);root->Children->Append(top);
    auto title=label(L"UPSTATION  /  XBOX QA INSPECTOR",30);title->Foreground=ref new SolidColorBrush(ColorHelper::FromArgb(255,110,231,160));top->Children->Append(title);
    top->Children->Append(label(L"v0.3 BETA  |  Diagnostico nativo x64  |  Testes limitados ao sandbox UWP",16));
    resources_=label(L"Detectando recursos...",16);resources_->Margin=Thickness(0,7,0,7);top->Children->Append(resources_);
    auto nav=ref new StackPanel();nav->Orientation=Orientation::Horizontal;top->Children->Append(nav);
    auto menu=[&](const wchar_t* text,unsigned page){auto b=ref new Button();b->Content=ref new String(text);b->Margin=Thickness(0,0,8,8);b->Click+=ref new RoutedEventHandler([this,page](Object^,RoutedEventArgs^){showPage(page);});nav->Children->Append(b);return b;};
    auto first=menu(L"Automatico",0);menu(L"Individual",1);menu(L"Avancado",2);menu(L"Historico",3);
    auto common=ref new StackPanel();common->Orientation=Orientation::Horizontal;common->Margin=Thickness(0,0,0,8);top->Children->Append(common);
    duration_=selector(common,L"Tempo por etapa",{L"1 min",L"5 min",L"15 min",L"30 min",L"1 h",L"2 h",L"4 h",L"8 h"},1);
    auto remote=ref new StackPanel();remote->Margin=Thickness(0,0,12,0);remote->Children->Append(label(L"Monitor PC - IPv4 (opcional)",15));monitorIp_=ref new TextBox();monitorIp_->MinWidth=220;monitorIp_->PlaceholderText=L"192.168.1.100";monitorIp_->MaxLength=15;remote->Children->Append(monitorIp_);common->Children->Append(remote);
    detailed_=ref new CheckBox();detailed_->Content=L"Log local detalhado";common->Children->Append(detailed_);
    actions_=ref new StackPanel();top->Children->Append(actions_);
    home_=ref new StackPanel();individual_=ref new StackPanel();advanced_=ref new StackPanel();actions_->Children->Append(home_);actions_->Children->Append(individual_);actions_->Children->Append(advanced_);
    auto row=[&](StackPanel^ parent){auto r=ref new StackPanel();r->Orientation=Orientation::Horizontal;parent->Children->Append(r);return r;};
    auto add=[this](StackPanel^ r,const wchar_t* caption,const wchar_t* key){auto b=ref new Button();b->Content=ref new String(caption);b->Tag=ref new String(key);b->MinWidth=100;b->Margin=Thickness(0,0,8,8);b->Click+=ref new RoutedEventHandler([this](Object^ sender,RoutedEventArgs^){start(safe_cast<String^>(safe_cast<Button^>(sender)->Tag));});r->Children->Append(b);return b;};
    home_->Children->Append(label(L"Sequencia QA: SSD, CPU, RAM, GPU, carga combinada, transientes e repouso.",16));
    auto hr=row(home_);add(hr,L"Iniciar completo",L"COMPLETO");add(hr,L"Alimentacao automatica",L"POWER_AUTO");add(hr,L"Burn-in",L"BURNIN");
    auto ir=row(individual_);add(ir,L"SSD",L"SSD");add(ir,L"CPU",L"CPU");add(ir,L"RAM",L"RAM");add(ir,L"GPU compute",L"GPU");add(ir,L"CPU + GPU",L"COMBINADO");add(ir,L"Repouso",L"IDLE");
    auto opt=row(advanced_);
    workers_=selector(opt,L"Threads CPU",{L"Auto",L"4",L"8",L"12",L"16"},0);size_=selector(opt,L"Arquivo SSD",{L"256 MiB",L"1 GiB",L"2 GiB",L"4 GiB"},1);reads_=selector(opt,L"Passagens SSD",{L"2 (seq + aleat.)",L"5 (1 + 4)",L"10 (1 + 9)"},0);ramSize_=selector(opt,L"Limite RAM",{L"Auto",L"256 MiB",L"512 MiB",L"1 GiB",L"2 GiB",L"3 GiB"},0);
    auto pulse=row(advanced_);pulseMode_=selector(pulse,L"Transiente",{L"CPU",L"GPU",L"CPU + GPU",L"CPU / GPU alternadas",L"CPU + GPU + SSD"},2);profile_=selector(pulse,L"Perfil",{L"Fixo",L"Aleatorio",L"Varredura",L"Picos curtos",L"Retirada",L"Progressivo"},0);
    pulseHigh_=selector(pulse,L"Alta (preset)",{L"50 ms",L"100 ms",L"250 ms",L"500 ms",L"1 s",L"5 s"},1);pulseLow_=selector(pulse,L"Baixa (preset)",{L"50 ms",L"100 ms",L"250 ms",L"500 ms",L"1 s",L"5 s"},1);
    auto custom=row(advanced_);auto numeric=[&](StackPanel^ r,const wchar_t* title){auto g=ref new StackPanel();g->Margin=Thickness(0,0,12,0);g->Children->Append(label(ref new String(title),14));auto t=ref new TextBox();t->MinWidth=125;t->PlaceholderText=L"Preset";t->MaxLength=5;g->Children->Append(t);r->Children->Append(g);return t;};
    customHigh_=numeric(custom,L"Alta ms (50-60000)");customLow_=numeric(custom,L"Baixa ms (50-60000)");highLevel_=selector(custom,L"Carga alta",{L"25%",L"50%",L"75%",L"100%"},3);lowLevel_=selector(custom,L"Carga baixa",{L"0%",L"25%",L"50%",L"75%"},0);
    auto ar=row(advanced_);add(ar,L"Iniciar transiente",L"TRANSIENT");add(ar,L"CPU",L"CPU");add(ar,L"GPU",L"GPU");add(ar,L"RAM",L"RAM");add(ar,L"SSD",L"SSD");
    stop_=ref new Button();stop_->Content=L"Parar";stop_->IsEnabled=false;stop_->Margin=Thickness(0,0,0,8);stop_->Click+=ref new RoutedEventHandler([](Object^,RoutedEventArgs^){state->stop=true;});top->Children->Append(stop_);
    stage_=label(L"Etapa: pronto",17);stage_->Foreground=ref new SolidColorBrush(ColorHelper::FromArgb(255,110,231,160));top->Children->Append(stage_);
    status_=label(L"Pronto.",16);status_->Margin=Thickness(0,0,0,8);top->Children->Append(status_);showPage(0);
    auto border=ref new Border();border->Background=ref new SolidColorBrush(ColorHelper::FromArgb(255,23,32,43));border->Padding=Thickness(12);Grid::SetRow(border,1);root->Children->Append(border);
    scroll_=ref new ScrollViewer();scroll_->VerticalScrollBarVisibility=ScrollBarVisibility::Auto;scroll_->HorizontalScrollBarVisibility=ScrollBarVisibility::Disabled;
    logs_=label(from_utf8(state->snapshot()),14);logs_->FontFamily=ref new FontFamily(L"Consolas");scroll_->Content=logs_;border->Child=scroll_;
    Window::Current->Content=root;Window::Current->VisibilityChanged+=ref new WindowVisibilityChangedEventHandler(this,&App::visibility);Window::Current->Activate();first->Focus(FocusState::Programmatic);
    display_=ref new DisplayRequest();timer_=ref new DispatcherTimer();Windows::Foundation::TimeSpan ts;ts.Duration=10000000;timer_->Interval=ts;timer_->Tick+=ref new Windows::Foundation::EventHandler<Object^>(this,&App::tick);timer_->Start();tick(nullptr,nullptr);
}
void App::showPage(unsigned page){home_->Visibility=page==0?Visibility::Visible:Visibility::Collapsed;individual_->Visibility=page==1?Visibility::Visible:Visibility::Collapsed;advanced_->Visibility=page==2?Visibility::Visible:Visibility::Collapsed;}
void App::start(String^ name){
    if(state->running.exchange(true))return;
    qa::Settings c;static const int mins[]={1,5,15,30,60,120,240,480};static const unsigned threads[]={0,4,8,12,16},sizes[]={256,1024,2048,4096},passes[]={2,5,10};
    c.minutes=mins[std::max(0,duration_->SelectedIndex)];c.threads=threads[std::max(0,workers_->SelectedIndex)];c.ssdMiB=sizes[std::max(0,size_->SelectedIndex)];c.readPasses=passes[std::max(0,reads_->SelectedIndex)];
    static const unsigned pulseMs[]={50,100,250,500,1000,5000};c.pulseMode=unsigned(std::max(0,pulseMode_->SelectedIndex));c.pulseRandom=false;c.pulseProfile=unsigned(std::max(0,profile_->SelectedIndex));c.pulseHigh=parse_ms(customHigh_->Text,pulseMs[std::min(5,std::max(0,pulseHigh_->SelectedIndex))]);c.pulseLow=parse_ms(customLow_->Text,pulseMs[std::min(5,std::max(0,pulseLow_->SelectedIndex))]);c.highIntensity=25u*(1u+unsigned(std::max(0,highLevel_->SelectedIndex)));c.lowIntensity=std::min(c.highIntensity,25u*unsigned(std::max(0,lowLevel_->SelectedIndex)));static const unsigned ramSizes[]={0,256,512,1024,2048,3072};c.ramMiB=ramSizes[std::max(0,ramSize_->SelectedIndex)];std::wstring ip(monitorIp_->Text->Data());c.monitorIp.assign(ip.begin(),ip.end());c.detailedLocal=detailed_->IsChecked&&detailed_->IsChecked->Value;
    c.memoryLimit=MemoryManager::AppMemoryUsageLimit;c.memoryUsed=MemoryManager::AppMemoryUsage;c.logical=logical_count();c.gameMode=game_mode();previousGame_=c.gameMode;
    std::wstring w(name->Data());std::string key(w.begin(),w.end());if(key!="BURNIN"&&key!="IDLE"&&c.minutes>30)c.minutes=30;state->stop=false;
    try{std::thread([s=state,key,c]{qa::run(*s,key,c);}).detach();}catch(...){state->running=false;state->log("ERRO: nao foi possivel criar worker");}
    tick(nullptr,nullptr);
}
void App::tick(Object^,Object^){
    bool active=state->running.load(),game=game_mode();auto memory=MemoryManager::AppMemoryUsageLimit;auto used=MemoryManager::AppMemoryUsage;
    std::wstring r=L"Game Mode: ";r+=game?L"SIM":L"NAO / NAO CONFIRMADO";r+=L"  |  CPU logicas visiveis: "+std::to_wstring(logical_count())+L"  |  CPU sets exclusivos esperados: "+std::to_wstring(exclusive_count())+L"  |  RAM app: "+std::to_wstring(used/MiB)+L" / "+std::to_wstring(memory/MiB)+L" MiB";resources_->Text=str(r);
    if(active&&previousGame_&&!game){state->stop=true;state->log("AVISO: recursos Game Mode perdidos; cancelamento solicitado");}previousGame_=game;
    duration_->IsEnabled=!active;workers_->IsEnabled=!active;size_->IsEnabled=!active;reads_->IsEnabled=!active;pulseMode_->IsEnabled=!active;pulseHigh_->IsEnabled=!active;pulseLow_->IsEnabled=!active;
    profile_->IsEnabled=!active;highLevel_->IsEnabled=!active;lowLevel_->IsEnabled=!active;ramSize_->IsEnabled=!active;customHigh_->IsEnabled=!active;customLow_->IsEnabled=!active;monitorIp_->IsEnabled=!active;detailed_->IsEnabled=!active;
    for(unsigned i=0;i<actions_->Children->Size;i++){auto panel=safe_cast<StackPanel^>(actions_->Children->GetAt(i));for(unsigned j=0;j<panel->Children->Size;j++){auto r=dynamic_cast<StackPanel^>(panel->Children->GetAt(j));if(!r)continue;for(unsigned k=0;k<r->Children->Size;k++){auto b=dynamic_cast<Button^>(r->Children->GetAt(k));if(b)b->IsEnabled=!active;}}}stop_->IsEnabled=active;stage_->Text=from_utf8(state->status());
    if(active&&!displayActive_){stop_->Focus(FocusState::Programmatic);try{display_->RequestActive();displayActive_=true;}catch(Exception^){} }if(!active&&displayActive_){try{display_->RequestRelease();}catch(Exception^){}displayActive_=false;}
    if(state->logError)status_->Text=L"AVISO: gravacao persistente falhou. Anote a tela; nao considere o log duravel.";else if(active)status_->Text=state->stop?L"Cancelamento solicitado; aguardando operacao atual.":L"Executando. Mantenha o app em primeiro plano e a ventilacao livre.";else status_->Text=L"Pronto. Confira SESSION END e os resultados no log abaixo.";
    String^ text=from_utf8(state->snapshot());if(logs_->Text!=text){logs_->Text=text;scroll_->UpdateLayout();scroll_->ChangeView(nullptr,scroll_->ScrollableHeight,nullptr,true);}
}
void App::suspend(Object^,SuspendingEventArgs^){if(state->running){state->stop=true;state->log("AVISO: suspensao solicitada pelo sistema; teste interrompido");}}
void App::visibility(Object^,Windows::UI::Core::VisibilityChangedEventArgs^ e){if(!e->Visible&&state->running){state->stop=true;state->log("AVISO: app perdeu visibilidade; teste interrompido");}}
