# UPStation Games | Xbox QA Inspector v0.2 BETA

Projeto nativo C++ x64, UWP, Direct3D 12. Destinado a testes de bancada no Xbox Series X|S em Developer Mode. O pacote inclui o **codigo-fonte**, compilacao automatizada e instrucoes. **Nao inclui APPX ja compilado.** O SDK Windows/MSVC e um Xbox fisico sao necessarios para validar a compilacao, instalacao e carga real. A interface e o driver D3D12 ainda nao foram exercitados no console.

## Antes de usar em console de cliente

Para um console novo com apenas tres dias de uso e garantia ativa, a troca/garantia e preferivel. Nao abra o aparelho. A ativacao do Developer Mode e uma alteracao oficial de configuracao, mas envolve uma conta de desenvolvedor, registro do dispositivo, area de armazenamento propria e reinicializacoes. Obtenha autorizacao do cliente antes. Nao use a conta pessoal do cliente para registrar o console sem consentimento; nao restaure o aparelho nem apague dados. Valide primeiro em uma unidade propria funcional. O app nao grava firmware, nao formata o SSD, nao acessa particoes de jogos nem exige desbloqueio. Mantenha ventilacao livre e acompanhe o teste. Interrompa se houver comportamento termico anormal.

## 1. Compilar (PC Windows)

1. Instale Visual Studio 2022 Community: https://visualstudio.microsoft.com/vs/community/ .
2. No Visual Studio Installer, marque **Desenvolvimento para Plataforma Universal do Windows (UWP)** (ou desenvolvimento de aplicativos Windows com componentes UWP). Em componentes individuais, confirme **C++ Universal Windows Platform tools / C++ UWP tools**, MSVC v143 x64/x86, Windows SDK 10.0.22621.0 ou superior, e ferramentas MSBuild. O SDK deve incluir `fxc.exe`, `signtool.exe` e `Windows.winmd`.
3. Extraia o ZIP para uma pasta local simples, por exemplo `C:\XboxQA`. Dê duplo clique em `COMPILAR.cmd`. Alternativa no PowerShell: `powershell -ExecutionPolicy Bypass -File .\build.ps1 -Clean`. Isso limita o bypass da politica de execucao ao processo chamado; nao altera a politica global.
4. Se a compilacao concluir, a pasta `dist` contera `Xbox_QA_Inspector_0.2_x64.appx`, `Dependencies` (se geradas pelo MSBuild), `UPStation_QA_Test.cer` e `SHA256.txt`. O script usa um certificado autoassinado de teste e nao instala certificados confiaveis no Windows.
5. Se falhar, copie o primeiro erro do MSBuild/FXC/SignTool e o log. Nao ignore falhas de compilacao. Nenhum APPX utilizavel e prometido antes dessa etapa. O projeto `XboxQA.vcxproj` tambem pode ser aberto diretamente no Visual Studio.

### Alternativa: GitHub Actions

O repositorio inclui `.github/workflows/build-uwp.yml`. Crie um repositorio separado (ex.: `xbox-qa-inspector`), adicione todo o conteudo extraido, inclusive `.github`, e abra Actions > Build Xbox QA Inspector (x64) > Run workflow. Se o job concluir, baixe o artefato `Xbox_QA_Inspector_x64`. O workflow e fornecido mas ainda nao foi executado; o runner pode precisar de componentes UWP adicionais. Nao envie credenciais nem certificados privados para o repositorio. Nao ha publicacao automatica.

## 2. Ativar Developer Mode no Xbox

1. Na Microsoft Store do Xbox, instale **Xbox Dev Mode** e abra o aplicativo.
2. Anote o codigo de ativacao. No PC, cadastre/acesse a conta de desenvolvedor no Partner Center: https://partner.microsoft.com/ . Abra https://partner.microsoft.com/xboxconfig/devices e adicione o console usando o codigo. Consulte os requisitos atuais do cadastro, pois podem variar. O console precisa estar conectado a internet para ativacao.
3. Siga as instrucoes do aplicativo e selecione **Switch and restart** para entrar em Developer Mode. O Dev Home abrira. Jogos retail nao executam nesse modo; e possivel voltar ao Retail Mode.
4. Em Dev Home > Remote Access > Remote Access Settings, habilite **Xbox Device Portal** e configure usuario e senha. Use apenas na rede local de confianca. Anote a URL HTTPS mostrada (geralmente `https://IP_DO_XBOX:11443`).
5. No PC, na mesma rede, abra a URL e autentique-se. A interface local pode exibir aviso de certificado autoassinado; confirme que o IP e o do seu proprio Xbox antes de prosseguir.
6. Em **Home / My games & apps**, clique **Add** ou **Install app**. Selecione o APPX gerado em `dist` e anexe as dependencias x64 requeridas. Instale. O pacote usa certificado de teste; se o portal recusar a assinatura, consulte a mensagem de erro e o procedimento de confianca de certificado para o ambiente de desenvolvimento, sem desativar verificacoes de seguranca globalmente.
7. No Dev Home, abra as opcoes do Xbox QA Inspector e, se disponivel, mude o tipo **App** para **Game**. A capacidade `expandedResources` esta no manifesto. Execute e confira na interface o limite de memoria e o estado de Game Mode. Se nao estiver confirmado, nao assuma os recursos ampliados. Alguns sistemas podem variar a interface.
8. Para retornar ao uso normal, feche o app e use **Leave developer mode**. Se aparecer opcao de excluir jogos/apps sideloaded, desmarque-a caso queira preservar o teste. Volte ao Retail Mode. Desative o Device Portal/Remote Access quando nao for mais necessario.

## 3. Testes de bancada

| Botao | O que executa | Limitacao |
| --- | --- | --- |
| SSD | Arquivo proprio de 256 MiB/1/2/4 GiB, dados dependentes de endereco e seed, flush, reabertura, verificacao sequencial completa, uma ou mais leituras aleatorias completas em blocos de 1 MiB, 4096 leituras de 4 KiB. Compara todos os bytes em palavras de 32 bits, registra offset e valores da primeira divergencia, tempos e taxa de E/S. | QD1, sem acesso a SMART, NVMe Admin, setores fisicos, PCIe counters ou particoes do sistema. Tenta NO_BUFFERING + WRITE_THROUGH; o ambiente virtual e caches do dispositivo podem continuar presentes. Se o modo direto for recusado na abertura, fallback identificado no log, resultado INCONCLUSIVO mesmo que os dados confiram. |
| CPU | Threads nativas (auto ou 4/8/12/16), AVX2 e FMA se suportados por CPUID/XGETBV, fallback escalar, comparacao de resultados esperados. | Nao mede cobertura de todas as unidades nem assegura 100% da APU; contagem visivel nao equivale a nucleos exclusivos. |
| RAM | Alocacao calculada a partir do limite e uso do app (70% da folga menos reserva, arredondada, teto 3 GiB), padroes alternados e por endereco/complemento; preenche a regiao inteira antes de conferir. | Sem acesso ao mapa fisico, sem cobertura de todos os bancos de GDDR6. |
| GPU | D3D12 compute, adaptador hardware (nao WARP), shader precompilado, 262144 lanes, 256 iteracoes, readback e comparacao integral com CPU. | Nao cobre pipeline grafico completo (raster, texturas, ray tracing etc.), sem medicao direta de ocupacao; nao equivale a FurMark ou QA de fabrica. |
| CPU + GPU | Carga simultanea dos dois motores pelo tempo selecionado. | Estresse indireto de VRM e termica; nao mede tensoes ou temperaturas. |
| Completo | SSD, CPU, RAM, GPU, combinado em sequencia; para em falha, continua se uma etapa for inconclusiva. | Duracao selecionada e por etapa de stress, nao pelo SSD. Uma passagem completa de RAM ou operacao de E/S pode ultrapassar o tempo escolhido. |

O SSD grava apenas `qa_ssd_test.bin` dentro do `LocalState` do proprio app. A cada execucao o arquivo anterior com esse nome e substituido. O teste normal grava uma vez e depois apenas releituras; ao concluir exclui o arquivo. Se houver falha/cancelamento, o arquivo pode permanecer. Remova-o pelo explorador do Device Portal, se necessario. Mantenha espaco suficiente na area reservada ao Dev Mode. Quota ou falta de espaco nao significa SSD defeituoso. O log `qa_log.txt` e preservado; nao e um ERRLOG oficial. Os comandos de parada sao cooperativos e nao interrompem imediatamente uma E/S bloqueada.

### Roteiro sugerido para o Series X com travamento aleatorio

- SSD: 1 GiB, 5 passagens (1 sequencial + 4 aleatorias), observe erros e latencias; se estavel, 4 GiB/10 passagens somente se houver espaco livre e autorizacao. Nao repetir gravacoes desnecessariamente.
- CPU: 5-10 minutos (na interface, 5 ou 15), threads Auto. Depois RAM, GPU e CPU+GPU por 5 ou 15 minutos cada, isoladamente.
- Compare com unidade Series X funcional usando mesmos parametros e modo. Observe o consumo e o comportamento termico externamente. Se o portal disponibilizar Performance, acompanhe CPU/GPU/E/S enquanto o teste roda. Use tempos e lotes verificados como indicadores, nao como porcentagem de utilizacao fisica.
- Se travar/desligar, religue e abra o mesmo app. O painel mostra as ultimas linhas do log. No Device Portal, se File Explorer estiver disponivel, abra o armazenamento local da aplicacao `UPStation.XboxQAInspector` e baixe `LocalState/qa_log.txt`. Preserve o arquivo antes de desinstalar ou resetar Dev Mode. O log guarda checkpoints com hora UTC e flush; perda de energia/SSD instavel pode impedir persistencia da ultima linha. Nao confunda ausencia de encerramento com prova de defeito: suspensao, encerramento forcado e perda de energia tambem causam isso.

### Interpretacao dos resultados

- `PASS`: verificacoes executadas passaram, nao certifica hardware perfeito.
- `FALHA_INTEGRIDADE`: divergencia de dados observada; repetir e cruzar com RAM/CPU para localizar a origem. SSD, controlador, PCIe, APU, memoria e software podem afetar o resultado.
- `ERRO_EXECUCAO`: falha de API, I/O, acesso, quota, driver ou timeout. Leia o HRESULT/Win32 e contexto; nao equivale automaticamente a defeito fisico.
- `INCONCLUSIVO` / `INCONCLUSIVO_PARCIAL`: recurso limitado ou API recusada; teste nao tem cobertura suficiente.
- `SESSION START` sem `SESSION END`: interrupcao, ultima etapa registrada e pista de investigacao, nao prova.

O acesso a dados do SSD e logico dentro do sandbox; nao confere dados de jogos retail, particoes protegidas, saude SMART ou integridade individual das NAND. O Developer Mode pode mascarar uma falha que so ocorre com jogos retail. Um console com defeito comprovado em apenas tres dias de uso deve ser encaminhado a garantia mesmo com testes PASS.

## 4. Validacao desta entrega

Executado no ambiente Linux: teste unitario dos padroes deterministicos (incluindo adulteracao de um bit e troca de offset/seed), teste nativo AVX2/FMA em CPU x64 do ambiente Linux, verificacao de XML e YAML. Nao executado: MSBuild UWP, FXC, empacotamento/assinatura, Device Portal, GPU real, carga termica e E/S no Xbox. A versao e experimental; reporte erros com log e versao do sistema.

## Referencias publicas

- Recursos UWP no Xbox: https://learn.microsoft.com/en-us/previous-versions/windows/uwp/xbox-apps/system-resource-allocation
- Ativacao: https://learn.microsoft.com/en-us/previous-versions/windows/uwp/xbox-apps/devkit-activation
- Portal: https://learn.microsoft.com/en-us/previous-versions/windows/uwp/xbox-apps/device-portal-xbox
- Game Mode: https://learn.microsoft.com/en-us/windows/win32/api/expandedresources/nf-expandedresources-hasexpandedresources
- E/S: https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-createfile2
- Flush: https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-flushfilebuffers

## v0.2: Power Transient
CPU, GPU, CPU+GPU ou CPU/GPU alternadas; fases configuraveis 50 ms a 5 s ou aleatorias. Recursos permanecem inicializados; novos lotes sao bloqueados entre fases e operacoes em voo sao drenadas. Log amostrado a cada dois segundos, nao por borda; pode perder ultima transicao. Drenagem e scheduler afetam tempos reais. Nao mede corrente nem altera protecoes. Confirme amplitude e tempos com osciloscopio; um PASS nao exclui defeito de VRM. One S ainda nao validado fisicamente; teste primeiro em unidade propria. SSD separado continua disponivel; carga SSD pulsada ainda nao implementada. O modo aleatorio seleciona ambas as fases entre 50 e 5000 ms. O teste Completo permanece igual ao v0.1.
