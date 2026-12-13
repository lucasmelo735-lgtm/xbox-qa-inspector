# Guia técnico de diagnóstico

## Cobertura dos testes

| Teste | Implementação | Limitações |
| --- | --- | --- |
| CPU | Threads nativas Auto/4/8/12/16, AVX2/FMA detectadas por CPUID/XGETBV, alternativa escalar e verificação de resultados | Núcleos lógicos visíveis não equivalem a núcleos exclusivos; sem garantia de 100% da APU |
| GPU | DirectX 12 compute em adaptador de hardware, shader pré-compilado, 262.144 elementos, 256 iterações, readback e comparação com CPU | Não cobre toda a rasterização, texturas ou ray tracing; não mede ocupação física |
| RAM | Padrões alternados, por endereço e complemento; região preenchida antes da verificação; alocação adaptada ao limite do app, até 3 GiB | Sem mapeamento físico de bancos ou cobertura integral da GDDR |
| SSD | Arquivo próprio de 256 MiB/1/2/4 GiB; escrita, flush, reabertura, comparação integral, leitura sequencial e aleatória de 1 MiB e 4.096 leituras de 4 KiB; QD1 | Sem SMART, NVMe Admin, setores físicos ou contadores PCIe; caches/virtualização podem interferir |
| Power Transient | Threads e recursos gráficos permanecem inicializados; liberação e bloqueio de novos lotes; drenagem de operações em voo entre fases | O escalonador e a fila de GPU alteram os tempos efetivos. Não mede tensão ou corrente, nem força estados elétricos exatos |

O teste de SSD opera exclusivamente sobre `LocalState/qa_ssd_test.bin`. Grava uma vez e relê; tenta NO_BUFFERING e WRITE_THROUGH. Quando o modo direto não é confirmado, o resultado é inconclusivo mesmo que os dados confiram. O arquivo é removido após execução normal, mas pode permanecer em caso de falha/cancelamento. Falta de espaço ou quota não prova defeito.

## Roteiro de bancada

### Travamento durante jogos

1. SSD: 1 GiB e cinco passagens (uma sequencial + quatro aleatórias).
2. CPU, RAM e GPU isoladas: cinco minutos por etapa.
3. Carga combinada CPU + GPU: 15 minutos.
4. Compare com unidade funcional do mesmo modelo, usando os mesmos parâmetros. Se necessário, amplie o teste do SSD para 4 GiB e dez passagens, evitando gravações repetidas desnecessárias.

### Desligamento aleatório / alimentação

1. Power Transient, CPU + GPU, 100 ms alta / 100 ms baixa, durante 15 minutos (5 Hz nominais).
2. Experimente fases de 50, 250, 500, 1000 e 5000 ms, ou o modo aleatório (ambas as fases entre 50 e 5000 ms).
3. Separe CPU e GPU e experimente o modo alternado para ajudar a localizar o setor.
4. Monitore 12 V, VIN SENSE, CURRENT SENSE, V_CPU/V_GFX e PWRGD/OCP conforme o esquema e os pontos de teste do modelo. Compare a resposta na subida e retirada de carga.

Os checkpoints de transientes são amostrados, aproximadamente a cada dois segundos, e não registram necessariamente a última borda. A drenagem de operações pode prolongar fases; atrasos acima de 20% da fase são sinalizados como inconclusivos. A carga pulsada simultânea com SSD ainda não está implementada. O teste Completo não inclui transientes.

## Logs e resultados

- `PASS`: verificações executadas passaram; não certifica o hardware.
- `FALHA_INTEGRIDADE`: divergência de dados; repita e cruze os resultados de SSD, RAM, CPU e GPU.
- `ERRO_EXECUCAO`: erro de API, E/S, quota, driver ou timeout; consulte HRESULT/Win32 e contexto.
- `INCONCLUSIVO` / `INCONCLUSIVO_PARCIAL`: cobertura ou recurso insuficiente.
- `SESSION START` sem `SESSION END`: interrupção por desligamento, travamento, suspensão ou encerramento forçado.

O log UTC é atualizado em `LocalState/qa_log.txt`. Se o console desligar, reabra o app e consulte o painel ou o File Explorer do Device Portal, quando disponível. Salve o log antes de desinstalar ou redefinir o modo de desenvolvimento. Perda de energia ou instabilidade do armazenamento pode impedir a persistência da última linha. Este não é o ERRLOG interno do SMC.

## Limites e validação

O pacote v0.2 foi compilado e assinado em Windows pelo GitHub Actions. Testes físicos no Xbox ainda são necessários. Os testes de padrões e CPU da base v0.1 foram executados em ambiente x64 Linux; isso não valida a GPU ou o armazenamento do console.

Mantenha a ventilação livre, acompanhe o teste e interrompa se houver comportamento térmico anormal. Use somente o Device Portal em rede confiável. Nunca desabilite proteções nem modifique firmware para executar o aplicativo.

## Referências

- [Recursos UWP no Xbox](https://learn.microsoft.com/en-us/previous-versions/windows/uwp/xbox-apps/system-resource-allocation)
- [Ativação do Developer Mode](https://learn.microsoft.com/en-us/previous-versions/windows/uwp/xbox-apps/devkit-activation)
- [Xbox Device Portal](https://learn.microsoft.com/en-us/previous-versions/windows/uwp/xbox-apps/device-portal-xbox)
- [HasExpandedResources](https://learn.microsoft.com/en-us/windows/win32/api/expandedresources/nf-expandedresources-hasexpandedresources)
- [CreateFile2](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-createfile2)
- [FlushFileBuffers](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-flushfilebuffers)
