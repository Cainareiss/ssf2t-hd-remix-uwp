# SSF2T HD Remix para Xbox Series

Esta primeira compilação é um diagnóstico instalável em modo desenvolvedor. Ao abrir, o programa cria `LocalState/game`, verifica os arquivos do jogador e tenta criar um dispositivo Direct3D 12. O verificador de arquivos é o mesmo do projeto para PC. O resultado da criação do dispositivo aparece na tela. Esta versão ainda não executa lutas.

## Testar no console

1. Instale o MSIX x64 pelo Device Portal do Xbox. Se o Portal solicitar a dependência Microsoft.VCLibs, use o APPX em `Dependencies/x64` do ZIP.
2. Abra o aplicativo uma vez. Em File Explorer no Device Portal, abra o armazenamento local do aplicativo e copie o conteúdo extraído do seu pacote XBLA para `LocalState/game`.
3. Na tela do console, selecione **Verificar novamente** com A. O jogo base esperado é a edição 0.0.1.3, título `584108A4`, com `default.xex` e `flog_x360.fpg`. O verificador também identifica o Title Update 0.0.2.3 quando existe um `default.xexp` compatível.

## Compilação e integração do jogo

A partir de um terminal de desenvolvimento x64 UWP do Visual Studio 2022, execute `pwsh -File uwp/build.ps1`. O pacote de teste e a dependência ficam em `out/uwp/kit`. A branch `port/xbox-uwp` também tem uma compilação para Windows no GitHub Actions.

O executável do diagnóstico é independente do código gerado do jogo. Para compilar a imagem base, o projeto original verifica o SHA-256 de `game/extracted/default.xex` e executa `tools/codegen.ps1` com ReXGlue 0.10.0. O Title Update é opcional. Os dados do jogo e a saída de recompilação ficam fora do Git. Para executar uma luta no Xbox ainda é preciso portar o host e o runtime ReXGlue com os patches do projeto, adaptar a apresentação gráfica à janela UWP, conectar áudio e controles e validar o resultado no console.
