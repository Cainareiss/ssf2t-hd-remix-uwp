# SSF2T HD Remix para Xbox Series

O pacote `Diagnostico` 0.1.x é um diagnóstico instalável em modo desenvolvedor. O host nativo separado em `uwp/game` tem uma rota de compilação `Experimental` 0.2.x que inclui a imagem recompilada real; a execução de uma luta no Xbox ainda não foi validada.

No diagnóstico, ao abrir, o programa cria `LocalState/game`, verifica os arquivos do jogador e tenta criar um dispositivo Direct3D 12. O verificador de arquivos é o mesmo do projeto para PC. O resultado da criação do dispositivo aparece na tela. Esta versão ainda não executa lutas.

## Testar no console

1. Instale o MSIX x64 pelo Device Portal do Xbox. Se o Portal solicitar a dependência Microsoft.VCLibs, use o APPX em `Dependencies/x64` do ZIP.
2. Abra o aplicativo uma vez. Em File Explorer no Device Portal, abra o armazenamento local do aplicativo e copie o conteúdo extraído do seu pacote XBLA para `LocalState/game`.
3. Na tela do console, selecione **Verificar novamente** com A. O jogo base esperado é a edição 0.0.1.3, título `584108A4`, com `default.xex` e `flog_x360.fpg`. O verificador também identifica o Title Update 0.0.2.3 quando existe um `default.xexp` compatível.

## Compilação e integração do jogo

A partir de um terminal de desenvolvimento x64 UWP do Visual Studio 2022, execute `pwsh -File uwp/build.ps1`. O pacote de teste e a dependência ficam em `out/uwp/kit`. A branch `port/xbox-uwp` também tem uma compilação para Windows no GitHub Actions.

O executável do diagnóstico é independente do código gerado do jogo. Para compilar a imagem base, o projeto original verifica o SHA-256 de `game/extracted/default.xex` e executa `tools/codegen.ps1` com ReXGlue 0.10.0. O Title Update é opcional. Os dados do jogo e a saída de recompilação ficam fora do Git. O host mínimo nativo, a superfície CoreWindow, XInputUap e XAudio2 estão implementados. O runtime completo e o plugin Xenos foram compilados e ligados no Actions; a validação do host com a imagem recompilada e do pacote no console permanece necessária.

## Camada gráfica nativa (em integração)

`uwp/prepare-runtime.py` exporta o commit fixado do ReXGlue e aplica as correções do jogo e os patches UWP em uma pasta nova. Não altera o checkout original nem os binários desktop. Exemplo:

```sh
python3 uwp/prepare-runtime.py --source /caminho/rexglue-sdk --output out/rexglue-uwp
```

O patch CoreWindow adiciona uma superfície que mantém a referência à janela WinRT, calcula o tamanho físico usando `RawPixelsPerViewPixel` e cria a swap chain D3D12 pela fila de comandos. O presenter seleciona essa superfície no alvo UWP e mantém tearing restrito às janelas desktop. A enumeração existente de superfícies preserva os valores anteriores.

O Actions aplica toda a sequência de patches e compila/linka a implementação da superfície com `WINAPI_FAMILY_APP`. A etapa `corewindow` não compila o presenter inteiro nem executa o jogo. A etapa `runtime` compila e liga o motor e o plugin Xenos completos. O app XAML de diagnóstico continua independente: uma janela XAML já possui sua swap chain; a superfície CoreWindow precisa de um host nativo `IFrameworkView`.

### Integração nativa em andamento

O preparador inclui os adaptadores `Window` e `WindowedAppContext` para CoreWindow/CoreDispatcher e uma entrada `IFrameworkView` que chama a fábrica real `REX_DEFINE_APP`. O tratamento de Voltar marca o evento como atendido. Os callbacks de repintura mantêm um estado separado da janela para não usar uma janela destruída.

Os patches selecionam XInputUap, sem carregar a DLL desktop, e XAudio2 em WindowsStore. O áudio usa uma thread MTA para manter e encerrar os objetos, buffers limitados a 64 quadros e o conversor estéreo do SDK. O worker e a decodificação XMA existentes continuam responsáveis pelo áudio do jogo. A reconexão de dispositivo de áudio e a suspensão/retomada completa ainda precisam ser exercitadas e concluídas.

`uwp/check-surface.ps1` liga a superfície e compila os adaptadores contra os cabeçalhos reais. `uwp/build-runtime.ps1` compila `rexruntime` e `rexgpu-xenos` completos. A execução [47546847125](https://github.com/Cainareiss/ssf2t-hd-remix-uwp/actions/runs/47546847125), commit `d2aa4e607aeec7d3d80a396f76587a5e85770a0f`, concluiu essa ligação e o teste comportamental do kernel no Windows. Isso não comprova execução no Xbox.

Para a preparação completa, inicialize os submódulos no checkout fixado e acrescente `--with-dependencies`. O preparador verifica os commits dos submódulos e exporta seu conteúdo versionado.

### Ainda necessário para uma versão jogável

O runtime também usa exportações do kernel ausentes do contrato oficial UWP
(`AddVectoredExceptionHandler`, remoção dos handlers, `PulseEvent` e
`TerminateThread`). O adaptador experimental resolve essas funções no módulo
de sistema já carregado e recusa inicialização se alguma faltar. Não substitui
as operações por respostas de sucesso. O teste `kernel-compat-check.cpp` exercita
uma falha real de escrita em memória protegida e o encerramento de uma thread
no runner Windows. Mesmo quando passar, isso não comprova disponibilidade ou
funcionamento dentro do AppContainer do Xbox; essa é uma pendência explícita.

- Conferir as importações dos binários finais e sua disponibilidade dentro do AppContainer do Xbox.
- Validar o host mínimo no console com os arquivos recompilados reais do jogo.
- Concluir suspensão/retomada, recuperação do dispositivo gráfico/áudio e validar os callbacks em execução.
- Gerar o pacote com o executável real e executar no console: boot do jogo, partida completa, imagem, áudio e controles.

O executável XAML e o MSIX de diagnóstico continuam independentes do host nativo. Eles não executam o jogo e não validam os backends nativos. Os dados e fontes derivados do jogo não são publicados no repositório.

Referências: [swap chain CoreWindow](https://learn.microsoft.com/en-us/windows/win32/api/dxgi1_2/nf-dxgi1_2-idxgifactory2-createswapchainforcorewindow), [plataformas Windows do SDL3](https://wiki.libsdl.org/SDL3/README-windows).

### Host nativo do jogo base

`uwp/game/main.cpp` é um host separado para iniciar a imagem recompilada original
0.0.1.3 pelo `ReXApp`. Usa `LocalState/game`, `saves`, `cache` e `metadata`; verifica
os arquivos antes de construir o runtime e a versão do XEX depois do carregamento.
Se faltarem arquivos, mostra uma tela simples com A para verificar novamente.
O host não inclui as extensões, mods e serviços online do launcher desktop.
A compilação isolada desse arquivo não valida a ligação nem a execução do jogo.

Com o runtime preparado e a imagem real em `generated/base`:

```powershell
./uwp/build-runtime.ps1 -Game
./uwp/build.ps1 -NativeBinaries out/build/uwp-game/bin -Revision 1
```

O alvo CMake exige a imagem gerada atual; não gera executável com guest fictício.
O empacotamento nativo exige o executável, `rexruntime.dll` e `rexgpu-xenos.dll`;
nunca usa o diagnóstico como substituto. Essa rota precisa completar a compilação
e os testes no console antes de ser considerada jogável. Os fontes gerados e os
arquivos do jogo devem permanecer fora do repositório público.

### Compilação privada com a imagem original

`uwp/private-build.yml` é um modelo para `.github/workflows/native-uwp.yml` em um
repositório privado separado. A execução recusa repositórios públicos, usa um
`default.xex` privado na raiz e recebe o commit do port como entrada. O gerador
Windows verifica o SHA-256 original e o alvo CMake verifica o stamp da imagem.
Geração, compilação e empacotamento acontecem no mesmo runner, sem enviar os
fontes derivados para o fork público. O workflow tem apenas `contents: read`.

A tentativa privada inicial gerou os 725 arquivos, mas a transferência para o
runner Windows falhou por cota de artefatos do GitHub. O fluxo de runner único
elimina essa transferência intermediária; a entrega do pacote final ainda usa
artefatos e depende de cota disponível. Não há publicação automática de releases.

`uwp/check-binaries.ps1` verifica arquitetura x64, a marca AppContainer e a ausência
de dependências conhecidas de backends desktop e de importações indevidas de `DllMain`.
Cada DLL UWP define sua própria rotina de entrada. É uma verificação estrutural,
não uma certificação de APIs nem prova de jogabilidade.

Os diálogos ImGui nativos recebem D-pad, analógico, A/B e botões de ombro
via XInputUap antes de cada frame. Perda de foco ou desconexão libera as teclas
virtuais. O host inclui a espera de fence da GPU usada pelo port original para
reduzir polling e encerra os drivers de entrada antes da destruição da janela.
Ao fechar o aplicativo, segue o encerramento direto do host desktop depois de
esvaziar o log, pois aguardar a thread do jogo no callback pode travar o fechamento.

No pacote nativo, use **A - Verificar y jugar** para tentar iniciar após copiar os
dados. Os arquivos devem ficar diretamente em `LocalState/game`, sem outra pasta
`game` aninhada. Não adicione `default.xexp` ao usar a imagem base.
O host grava em `LocalState/ssf2t-runtime.log` antes de verificar as exportações
de kernel do dispositivo, permitindo diagnosticar falhas anteriores ao carregamento.
