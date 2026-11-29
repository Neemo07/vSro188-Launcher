# Native Folder Map Tree (`Silkroad.exe` launcher)
Reconstructed from the embedded `__FILE__` paths, RTTI (`TypeDescriptor` / `CompleteObjectLocator`), MFC `CRuntimeClass` and `AFX_MSGMAP` objects, `.rdata` vtable clustering and `.text` link order.

## Build provenance
- **Target**: `Silkroad.exe` — PE32 x86, image base `0x00400000`, entry RVA `0x74F10`, GUI subsystem, 921,600 bytes.
- **Compiler**: MSVC 2005 (Visual Studio 8) / linker 8.0; MFC 8.0 + ATL + Winsock, GDI-only launcher (no D3D).
- **Embedded build paths**:
  - `D:\vss-od\jmx_serverframework\clientframework\clientnet\MassiveMsg.cpp`
  - `.\thread\threadmanager.cpp`
  - `f:\sp\vctools\vc7libs\ship\atlmfc\src\mfc\*.cpp` (MFC framework, not launcher TU)
- **Coverage**: 174 RTTI classes, 39 `CRuntimeClass` objects, 19 `AFX_MSGMAP` tables, 192 resolved thunk entries, 2,190 Hex-Rays functions, 6,541 strings, 65 resources.

## Module dependency order (bottom-up porting order)
```mermaid
flowchart TD
  GFX["GFXFileManager_x64 (external DLL boundary)"] --> CORE["JMX_Library/clientframework/core"]
  CORE --> NET["JMX_Library/clientframework/clientnet"]
  NET --> UI["Silkroad/Launcher/ui"]
  CORE --> UI
  UI --> APP["Silkroad/Launcher/app"]
  NET --> APP
  GFX --> APP
```

### Layers
1. `JMX_Library/clientframework/core/` — `CBase`, `CServiceObject`, `CSynchObject`, `CEventHandler`, `CServiceObjectSock`.
2. `JMX_Library/clientframework/clientnet/` — `CClientNet`, `CNetEngine`, `CClientProcess`, `CSockStream`, `CSockDatagram`, `CBlowFish`, `CFileSystem`, `CMassiveMsg`, thread manager.
3. `Silkroad/Launcher/ui/` — `CDIB`, `CProgress`, `CImgScrollBar`, `CImgComboBox`, `CImgStaticWnd`, `CBitmapCheckButton`, `CDivisionInfoButton`, `CDlgHoverButton`, `CToolBarButton`.
4. `Silkroad/Launcher/app/` — `CBSClientApp`, `CBSClientDlg`, `CAgreement`, `CConfigWindow`, `CDivisionWindow`, `CDownloadWindow`, `CArticleWindow`, `CDlgSelectHomePage`, managers (`CDivisionManager`, `CDownloadMgr`, `CArticleManager`, `CToolBarManager`, `CTextStringManager`, `CMemBufManager`, `CAutoFileManager`, `CStringProcess`), HTML drawers, `WinMain`.

## Directory & file tree

### `JMX_Library/clientframework/core/`
- `SynchObject.h` / `SynchObject.cpp` — `CSynchObject`, `CCriticalSectionBS`.
- `ServiceObject.h` / `ServiceObject.cpp` — `CServiceObject`, `CEventHandler`, `CBase`.
- `ServiceObjectSock.h` / `ServiceObjectSock.cpp` — `CServiceObjectSock`.

### `JMX_Library/clientframework/clientnet/`
- `ClientNet.h` / `ClientNet.cpp` — `CClientNet`, `CNetEngine`.
- `ClientProcess.h` / `ClientProcess.cpp` — `CClientProcess`.
- `SockStream.h` / `SockStream.cpp` — `CSockStream`.
- `SockDatagram.h` / `SockDatagram.cpp` — `CSockDatagram`.
- `BlowFish.h` / `BlowFish.cpp` — `CBlowFish`.
- `FileSystem.h` / `FileSystem.cpp` — `CFileSystem` / `IFile` asset I/O.
- `MassiveMsg.h` / `MassiveMsg.cpp` — verbatim `__FILE__` `D:\vss-od\jmx_serverframework\clientframework\clientnet\MassiveMsg.cpp`.
- `thread/threadmanager.h` / `thread/threadmanager.cpp` — verbatim `__FILE__` `.\thread\threadmanager.cpp`.
- `_clientnet_module.cpp` — link-order anchor for unnamed functions in the clientnet `.text` range.

### `Silkroad/Launcher/ui/`
- `DIB.h` / `DIB.cpp` — `CDIB` (512x512 8bpp fallback BMP synthesis, GDI bitmap registry).
- `Progress.h` / `Progress.cpp` — `CProgress`.
- `ImgScrollBar.h` / `ImgScrollBar.cpp` — `CImgScrollBar`.
- `ImgComboBox.h` / `ImgComboBox.cpp` — `CImgComboBox`.
- `ImgStaticWnd.h` / `ImgStaticWnd.cpp` — `CImgStaticWnd`.
- `BitmapCheckButton.h` / `BitmapCheckButton.cpp` — `CBitmapCheckButton`.
- `DivisionInfoButton.h` / `DivisionInfoButton.cpp` — `CDivisionInfoButton`.
- `DlgHoverButton.h` / `DlgHoverButton.cpp` — `CDlgHoverButton`.
- `ToolBarButton.h` / `ToolBarButton.cpp` — `CToolBarButton`.

### `Silkroad/Launcher/app/`
- `StdAfx.h` / `StdAfx.cpp` — precompiled-header equivalent (MFC/ATL/Winsock includes).
- `Resource.h` — dialog/control/resource IDs decoded from `.rsrc`.
- `BSClientApp.h` / `BSClientApp.cpp` — `CBSClientApp`, `WinMain`.
- `BSClientDlg.h` / `BSClientDlg.cpp` — `CBSClientDlg` (message map with 29 handlers).
- `Agreement.h` / `Agreement.cpp` — `CAgreement` (`config\agreement.txt`, ID 1027 "我同意").
- `ConfigWindow.h` / `ConfigWindow.cpp` — `CConfigWindow`.
- `DivisionWindow.h` / `DivisionWindow.cpp` — `CDivisionWindow`.
- `DownloadWindow.h` / `DownloadWindow.cpp` — `CDownloadWindow`.
- `ArticleWindow.h` / `ArticleWindow.cpp` — `CArticleWindow`.
- `DlgSelectHomePage.h` / `DlgSelectHomePage.cpp` — `CDlgSelectHomePage` (IDs 1024/1025).
- `Managers.h` / `Managers.cpp` — `CDivisionManager`, `CDownloadMgr`, `CArticleManager`, `CToolBarManager`, `CTextStringManager`, `CMemBufManager`, `CAutoFileManager`, `CStringProcess`.
- `HTMLDrawer.h` / `HTMLDrawer.cpp` — `CHTMLAtom`, `CHTMLDrawer`, `CHTMLFont`, `CMStream`.
- `_app_module.cpp` — link-order anchor for unnamed launcher functions.
