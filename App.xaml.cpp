#define NOMINMAX
#include <windows.h>
#include <expandedresources.h>
#include <string>
#include <thread>
#include <memory>
#include <algorithm>
#include <initializer_list>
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
    top->Children->Append(label(L"v0.2 BETA  |  Diagnostico nativo x64  |  Testes limitados ao sandbox UWP",16));
    resources_=label(L"Detectando recursos...",16);resources_->Margin=Thickness(0,7,0,7);top->Children->Append(resources_);
    auto options=ref new StackPanel();options->Orientation=Orientation::Horizontal;options->Margin=Thickness(0,0,0,8);top->Children->Append(options);
    duration_=selector(options,L"Tempo por etapa",{L"1 min",L"5 min",L"15 min",L"30 min"},1);
    workers_=selector(options,L"Threads CPU",{L"Auto",L"4",L"8",L"12",L"16"},0);
    size_=selector(options,L"Arquivo SSD",{L"256 MiB",L"1 GiB",L"2 GiB",L"4 GiB"},1);
    reads_=selector(options,L"Passagens SSD",{L"2 (seq + aleat.)",L"5 (1 + 4)",L"10 (1 + 9)"},0);
    auto pulse=ref new StackPanel();pulse->Orientation=Orientation::Horizontal;pulse->Margin=Thickness(0,0,0,8);top->Children->Append(pulse);
    pulseMode_=selector(pulse,L"Transiente",{L"CPU",L"GPU",L"CPU + GPU",L"CPU / GPU alternadas"},2);
    pulseHigh_=selector(pulse,L"Carga alta",{L"50 ms",L"100 ms",L"250 ms",L"500 ms",L"1 s",L"5 s",L"Aleatoria"},2);
    pulseLow_=selector(pulse,L"Carga baixa",{L"50 ms",L"100 ms",L"250 ms",L"500 ms",L"1 s",L"5 s"},2);
    actions_=ref new StackPanel();top->Children->Append(actions_);
    auto row1=ref new StackPanel();row1->Orientation=Orientation::Horizontal;actions_->Children->Append(row1);
    auto row2=ref new StackPanel();row2->Orientation=Orientation::Horizontal;actions_->Children->Append(row2);
    auto add=[this](StackPanel^ row,const wchar_t* caption,const wchar_t* key){auto b=ref new Button();b->Content=ref new String(caption);b->Tag=ref new String(key);b->MinWidth=118;b->Margin=Thickness(0,0,8,8);b->Click+=ref new RoutedEventHandler([this](Object^ sender,RoutedEventArgs^){start(safe_cast<String^>(safe_cast<Button^>(sender)->Tag));});row->Children->Append(b);return b;};
    auto first=add(row1,L"SSD",L"SSD");add(row1,L"CPU",L"CPU");add(row1,L"RAM",L"RAM");add(row1,L"GPU (DX12)",L"GPU");add(row2,L"CPU + GPU",L"COMBINADO");add(row2,L"Completo",L"COMPLETO");add(row2,L"Power Transient",L"TRANSIENT");
    stop_=ref new Button();stop_->Content=L"Parar";stop_->IsEnabled=false;stop_->Margin=Thickness(0,0,0,8);stop_->Click+=ref new RoutedEventHandler([](Object^,RoutedEventArgs^){state->stop=true;});row2->Children->Append(stop_);
    status_=label(L"Pronto. SSD usa arquivo de teste, nao toca nos arquivos dos jogos.",16);status_->Margin=Thickness(0,0,0,8);top->Children->Append(status_);
    auto border=ref new Border();border->Background=ref new SolidColorBrush(ColorHelper::FromArgb(255,23,32,43));border->Padding=Thickness(12);Grid::SetRow(border,1);root->Children->Append(border);
    scroll_=ref new ScrollViewer();scroll_->VerticalScrollBarVisibility=ScrollBarVisibility::Auto;scroll_->HorizontalScrollBarVisibility=ScrollBarVisibility::Disabled;
    logs_=label(from_utf8(state->snapshot()),14);logs_->FontFamily=ref new FontFamily(L"Consolas");scroll_->Content=logs_;border->Child=scroll_;
    Window::Current->Content=root;Window::Current->VisibilityChanged+=ref new WindowVisibilityChangedEventHandler(this,&App::visibility);Window::Current->Activate();first->Focus(FocusState::Programmatic);
    display_=ref new DisplayRequest();timer_=ref new DispatcherTimer();Windows::Foundation::TimeSpan ts;ts.Duration=10000000;timer_->Interval=ts;timer_->Tick+=ref new Windows::Foundation::EventHandler<Object^>(this,&App::tick);timer_->Start();tick(nullptr,nullptr);
}
void App::start(String^ name){
    if(state->running.exchange(true))return;
    qa::Settings c;static const int mins[]={1,5,15,30};static const unsigned threads[]={0,4,8,12,16},sizes[]={256,1024,2048,4096},passes[]={2,5,10};
    c.minutes=mins[std::max(0,duration_->SelectedIndex)];c.threads=threads[std::max(0,workers_->SelectedIndex)];c.ssdMiB=sizes[std::max(0,size_->SelectedIndex)];c.readPasses=passes[std::max(0,reads_->SelectedIndex)];
    static const unsigned pulseMs[]={50,100,250,500,1000,5000};c.pulseMode=unsigned(std::max(0,pulseMode_->SelectedIndex));c.pulseRandom=pulseHigh_->SelectedIndex==6;c.pulseHigh=pulseMs[std::min(5,std::max(0,pulseHigh_->SelectedIndex))];c.pulseLow=pulseMs[std::min(5,std::max(0,pulseLow_->SelectedIndex))];
    c.memoryLimit=MemoryManager::AppMemoryUsageLimit;c.memoryUsed=MemoryManager::AppMemoryUsage;c.logical=logical_count();c.gameMode=game_mode();previousGame_=c.gameMode;
    std::wstring w(name->Data());std::string key(w.begin(),w.end());state->stop=false;
    try{std::thread([s=state,key,c]{qa::run(*s,key,c);}).detach();}catch(...){state->running=false;state->log("ERRO: nao foi possivel criar worker");}
    tick(nullptr,nullptr);
}
void App::tick(Object^,Object^){
    bool active=state->running.load(),game=game_mode();auto memory=MemoryManager::AppMemoryUsageLimit;auto used=MemoryManager::AppMemoryUsage;
    std::wstring r=L"Game Mode: ";r+=game?L"SIM":L"NAO / NAO CONFIRMADO";r+=L"  |  CPU logicas visiveis: "+std::to_wstring(logical_count())+L"  |  CPU sets exclusivos esperados: "+std::to_wstring(exclusive_count())+L"  |  RAM app: "+std::to_wstring(used/MiB)+L" / "+std::to_wstring(memory/MiB)+L" MiB";resources_->Text=str(r);
    if(active&&previousGame_&&!game){state->stop=true;state->log("AVISO: recursos Game Mode perdidos; cancelamento solicitado");}previousGame_=game;
    duration_->IsEnabled=!active;workers_->IsEnabled=!active;size_->IsEnabled=!active;reads_->IsEnabled=!active;pulseMode_->IsEnabled=!active;pulseHigh_->IsEnabled=!active;pulseLow_->IsEnabled=!active;
    for(unsigned i=0;i<actions_->Children->Size;i++){auto row=safe_cast<StackPanel^>(actions_->Children->GetAt(i));for(unsigned j=0;j<row->Children->Size;j++){auto b=safe_cast<Button^>(row->Children->GetAt(j));b->IsEnabled=(b==stop_)?active:!active;}}
    if(active&&!displayActive_){stop_->Focus(FocusState::Programmatic);try{display_->RequestActive();displayActive_=true;}catch(Exception^){} }if(!active&&displayActive_){try{display_->RequestRelease();}catch(Exception^){}displayActive_=false;}
    if(state->logError)status_->Text=L"AVISO: gravacao persistente falhou. Anote a tela; nao considere o log duravel.";else if(active)status_->Text=state->stop?L"Cancelamento solicitado; aguardando operacao atual.":L"Executando. Mantenha o app em primeiro plano e a ventilacao livre.";else status_->Text=L"Pronto. Confira SESSION END e os resultados no log abaixo.";
    String^ text=from_utf8(state->snapshot());if(logs_->Text!=text){logs_->Text=text;scroll_->UpdateLayout();scroll_->ChangeView(nullptr,scroll_->ScrollableHeight,nullptr,true);}
}
void App::suspend(Object^,SuspendingEventArgs^){if(state->running){state->stop=true;state->log("AVISO: suspensao solicitada pelo sistema; teste interrompido");}}
void App::visibility(Object^,Windows::UI::Core::VisibilityChangedEventArgs^ e){if(!e->Visible&&state->running){state->stop=true;state->log("AVISO: app perdeu visibilidade; teste interrompido");}}
