# UPStation Xbox QA Inspector

**v0.2 BETA** — Diagnóstico de bancada para Xbox One e Xbox Series em Developer Mode, com C++ x64 e DirectX 12.

## Download

- [Baixar v0.2 compilada e assinada (ZIP)](https://github.com/lucasmelo735-lgtm/xbox-qa-inspector/actions/runs/49154342221/artifacts/16693068504)
- [Compilações e versões disponíveis no GitHub Actions](https://github.com/lucasmelo735-lgtm/xbox-qa-inspector/actions)

O ZIP contém o instalador MSIX, o certificado de teste, o SHA-256 e as dependências, quando geradas. É necessário entrar no GitHub para baixar o artefato. O download da v0.2 expira em 13/03/2027; após essa data, gere uma nova compilação.

**Status:** compilação, empacotamento e assinatura concluídos. Instalação e funcionamento físico no Xbox One S e Series X|S ainda não validados.

## Instalação no Xbox

1. Instale o aplicativo Xbox Dev Mode no console e siga a [ativação oficial](https://learn.microsoft.com/en-us/previous-versions/windows/uwp/xbox-apps/devkit-activation) com uma conta de desenvolvedor.
2. No Dev Home, habilite o Xbox Device Portal em Remote Access Settings e configure as credenciais.
3. Em um computador ou celular na mesma rede, abra o endereço HTTPS mostrado no console.
4. Em Add / Install app, envie o arquivo `Xbox_QA_Inspector_0.2_x64.msix` (ou APPX, conforme a compilação). Inclua as dependências x64 necessárias.
5. No Dev Home, altere o tipo do aplicativo para Game, se disponível, e confira os recursos detectados na interface.

O pacote usa certificado de teste; se houver erro de assinatura, confira a mensagem do portal e o procedimento oficial, sem desativar as verificações de segurança. Para voltar ao modo normal, use Leave Dev Mode. Preserve os dados de desenvolvimento se desejar conservar os logs.

## Testes disponíveis

| Teste | Função |
| --- | --- |
| CPU | Carga multithread, AVX2/FMA quando disponíveis e verificação dos cálculos |
| GPU | DirectX 12 compute, com comparação dos resultados |
| RAM | Integridade da memória acessível ao aplicativo |
| SSD | Escrita, leitura sequencial/aleatória, integridade e latência |
| CPU + GPU | Carga combinada contínua |
| Completo | Sequência SSD, CPU, RAM, GPU e carga combinada |
| Power Transient | Carga pulsada de CPU, GPU, CPU + GPU ou CPU/GPU alternadas; fases de 50 ms a 5 s ou aleatórias |

## Uso na bancada

Para investigar travamentos, comece pelos testes isolados. Para desligamentos intermitentes relacionados à alimentação, experimente Power Transient com CPU + GPU, 100 ms de carga alta e 100 ms de carga baixa (5 Hz nominais). Confirme a variação real de corrente com instrumentação externa.

Os resultados ficam no painel e em `LocalState/qa_log.txt`. Um início de sessão sem encerramento indica interrupção, não confirma a causa do defeito.

O aplicativo não modifica firmware, não acessa partições de jogos e não desabilita proteções. Trabalha dentro dos limites do UWP; não acessa todos os bancos físicos de RAM, SMART/NVMe ou sensores elétricos diretamente. Um resultado PASS não certifica o hardware. Valide primeiro em console próprio e obtenha autorização antes de usar em equipamento de cliente; para console novo com defeito, priorize a garantia.

[Guia técnico de diagnóstico e interpretação dos logs](https://github.com/lucasmelo735-lgtm/xbox-qa-inspector/blob/main/docs/diagnostico.md).

## Compilação (desenvolvimento)

- Windows com Visual Studio 2022, ferramentas C++ UWP/MSVC v143 x64 e Windows SDK 10.0.22621.0 ou superior (FXC, SignTool e Windows.winmd).
- Execute `COMPILAR.cmd` ou `powershell -ExecutionPolicy Bypass -File .\build.ps1 -Clean`.
- A saída assinada é gerada em `dist/`. No GitHub, use Actions → Build Xbox QA Inspector (x64) → Run workflow.

A versão anterior permanece em [release/v0.1](https://github.com/lucasmelo735-lgtm/xbox-qa-inspector/tree/release/v0.1).
