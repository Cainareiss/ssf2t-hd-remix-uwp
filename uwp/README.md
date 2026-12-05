# SSF2T HD Remix para Xbox Series

Esta primeira compilação é um diagnóstico instalável em modo desenvolvedor. Ao abrir, o programa cria `LocalState/game`, verifica os arquivos do jogador e tenta criar um dispositivo Direct3D 12. O verificador de arquivos é o mesmo do projeto para PC. O resultado da criação do dispositivo aparece na tela. Esta versão ainda não executa lutas.

## Testar no console

1. Instale o MSIX x64 pelo Device Portal do Xbox. Se o Portal solicitar a dependência Microsoft.VCLibs, use o APPX em `Dependencies/x64` do ZIP.
2. Abra o aplicativo uma vez. Em File Explorer no Device Portal, abra o armazenamento local do aplicativo e copie o conteúdo extraído do seu pacote XBLA para `LocalState/game`.
3. Na tela do console, selecione **Verificar novamente** com A. O jogo base esperado é a edição 0.0.1.3, título `584108A4`, com `default.xex` e `flog_x360.fpg`. O verificador também identifica o Title Update 0.0.2.3 quando existe um `default.xexp` compatível.

## Compilação e integração do jogo

A partir de um terminal de desenvolvimento x64 UWP do Visual Studio 2022, execute `pwsh -File uwp/build.ps1`. O pacote de teste e a dependência ficam em `out/uwp/kit`. A branch `port/xbox-uwp` também tem uma compilação para Windows no GitHub Actions.

O executável do diagnóstico é independente do código gerado do jogo. Para compilar a imagem base, o projeto original verifica o SHA-256 de `game/extracted/default.xex` e executa `tools/codegen.ps1` com ReXGlue 0.10.0. O Title Update é opcional. Os dados do jogo e a saída de recompilação ficam fora do Git. Para executar uma luta no Xbox ainda é preciso portar o host e o runtime ReXGlue com os patches do projeto, adaptar a apresentação gráfica à janela UWP, conectar áudio e controles e validar o resultado no console.

## Camada gráfica nativa (em integração)

`uwp/prepare-runtime.py` exporta o commit fixado do ReXGlue e aplica as correções do jogo e os patches UWP em uma pasta nova. Não altera o checkout original nem os binários desktop. Exemplo:

```sh
python3 uwp/prepare-runtime.py --source /caminho/rexglue-sdk --output out/rexglue-uwp
```

O patch CoreWindow adiciona uma superfície que mantém a referência à janela WinRT, calcula o tamanho físico usando `RawPixelsPerViewPixel` e cria a swap chain D3D12 pela fila de comandos. O presenter seleciona essa superfície no alvo UWP e mantém tearing restrito às janelas desktop. A enumeração existente de superfícies preserva os valores anteriores.

O Actions aplica toda a sequência de patches e compila/linka a implementação da superfície com `WINAPI_FAMILY_APP`. Essa verificação não compila o presenter inteiro nem executa o jogo. O app XAML de diagnóstico continua independente: uma janela XAML já possui sua swap chain; a superfície CoreWindow precisa de um host nativo `IFrameworkView`.

### Trabalho necessário para executar uma luta

- Implementar `Window` e `WindowedAppContext` nativos para CoreWindow/CoreDispatcher, incluindo suspensão, retomada, redimensionamento e retorno do controle.
- Adaptar o monitor/vblank do presenter: a implementação atual ainda consulta `MonitorFromWindow` e HWND.
- Substituir os backends SDL3 de entrada e áudio por backends compatíveis com UWP e conectar os controles ao runtime. SDL3 removeu o suporte a UWP; compilar o backend SDL atual com uma definição não resolve isso.
- Compilar o runtime e o plugin Xenos completos como UWP, corrigir os demais usos de APIs desktop e ligar o código recompilado.
- Executar no console para confirmar imagem, áudio, controles e uma luta completa.

Referências: [swap chain CoreWindow](https://learn.microsoft.com/en-us/windows/win32/api/dxgi1_2/nf-dxgi1_2-idxgifactory2-createswapchainforcorewindow), [plataformas Windows do SDL3](https://wiki.libsdl.org/SDL3/README-windows).
