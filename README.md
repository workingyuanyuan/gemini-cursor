# Gemini cursor

把 Gemini 變成跟著滑鼠移動的 Windows 桌面角色。預設的星萌貓會盯著游標、伸爪拍向點擊處，也會追星和打盹。工作室可以旋轉角色、逐格播放和顯示骨架。參考 [Cat Cursor](https://cat-cursor-xi.vercel.app/) 的互動方式，依使用者提供的 Gemini 插畫重新設計造型與動作。

[觀看星萌貓的拍擊示範](docs/GeminiCat.mp4)（9 秒，含音效和慢動作）

## 使用

在 Windows x64 上開啟 `GeminiCursor.exe`。執行檔內含模型、動畫、著色器、圖示和四個音效。保留系統原有的滑鼠指標和點擊位置，透明視窗可點擊穿透。程式不需安裝，也不會新增開機啟動項目。

再開一次，或按兩下系統匣圖示，就能使用工作室。首次使用或從舊版升級時，預設顯示星萌貓。程式會記住風格、高度、音效與全螢幕設定，音效預設關閉。游標移入工作室時，桌面角色會暫時隱藏。關閉工作室後，從系統匣的右鍵選單選擇「結束」才會退出程式。

點開工作室左上角的風格名稱，第一層只有 **星萌貓** 和 **其他**。點 **其他** 才會展開四款人形。也可以在系統匣圖示上按右鍵，選 **角色風格 → 其他**。選定後，下次啟動會沿用該造型。

在工作室按 **5** 可隨時換回星萌貓。按 **1 至 4** 只在「其他」展開時有效。按 **Esc** 可逐層收起選單。

<details>
<summary>其他人形與尺寸對照</summary>

| 其他選單內的按鍵 | 風格 | 特徵 |
| --- | --- | --- |
| 1 | 柔光插畫 | 藍紫漸層、柔光與淡色輪廓 |
| 2 | 奶霜公仔 | 柔霧色彩與圓潤的大頭比例 |
| 3 | 星彩動畫 | 明暗分層、彩色高光與細描邊 |
| 4 | 平塗貼紙 | 大頭小身、平塗色塊與白色外框 |

![星萌貓與四款人形的小尺寸對照](docs/Looks.png)

</details>

按左鍵或右鍵，星萌貓會用畫面同側的前掌拍向游標。按中鍵會雙爪撲下。按兩下左鍵會連拍。貓先抬掌，約 67 毫秒後前掌壓向按下的位置，短暫停住再回彈。螢幕邊緣空間不足時會縮短撲擊距離。拍擊只移動桌面角色，其他視窗照常接收點擊。

![繁體中文動作工作室](docs/Studio.png)

按 **P** 進入游標試玩。圖鑑支援拖曳旋轉、滾輪縮放、**B** 顯示骨架、空白鍵播放、左右鍵逐格移動。**Ctrl+S** 可儲存一張透明 PNG。**Ctrl+Shift+S** 將所選動作以 30 fps 輸出成一張透明序列圖。每格 256 像素，每列 10 格。匯出固定取景，保留風格及攝影角度。

所有手勢、鍵盤操作和移除方式見 [使用說明](docs/Guide.txt)。支援 `GeminiCursor.exe --studio` 及 `GeminiCursor.exe --exit`。只有偏好設定會寫入 `%LOCALAPPDATA%\Gemini cursor\preferences.ini`。滑鼠輸入只用於即時動作，不寫入檔案。

## 造型與動作

星萌貓保留粉金眼圈和一顆白色四芒星，只有尾巴從靛藍漸變成淡紫。人形款以兩張表情貼圖的比例、異色瞳、四芒星髮夾和全身圖的深藍星飾裙為主。用內建 ImageGen 製作 [Q 版三視圖](art/Gemini-turnaround.png)，並保留[繪圖提示詞](art/turnaround-prompt.txt)。角色由曲線、旋轉面和三角網格建立，頂點最多有四個骨骼權重。原始短音效以 Sound 生成。貓掌聲由原點擊聲疊合降調音軌並縮短尾音。

- [GeminiCat.blend](models/GeminiCat.blend) 和 [GeminiCat.glb](models/GeminiCat.glb) 含 26 根骨骼和 16 組貓咪動作。左右前掌各有一個定位點。桌面和試玩模式用投影後的掌心位置對準按下時的座標，雙爪以中點對準。
- [Gemini.blend](models/Gemini.blend) 含 49 根骨骼與 16 個可編輯動作。Blender 5.3 的 Layout 可看頂點顏色，Animation 可選取動作與骨骼。
- [Gemini.glb](models/Gemini.glb) 是原始骨架、動作與頂點色。另可產生四款 GLB，各自保留材質顏色、頭身比例與完整動作。它們使用 `KHR_materials_unlit`，將靜止姿勢的光色寫入頂點。Windows 中的動態高光、輪廓、地面影子與星光特效需要即時著色器。
- 桌面版使用 Direct3D 11 繪製，失去硬體加速時可使用 WARP。預覽與桌面版共用骨架、動作和著色器。小圖最高每像素取樣 16 次。小尺寸下會簡化細碎飾品。

![骨架顯示](docs/Skeleton.png)

## 從原始碼建置

Windows 使用 x64 Python 3.12 至 3.14、Python Launcher、Visual Studio 2022 的 C++ 桌面開發工具與含 FXC 的 Windows SDK。於專案根目錄執行下列命令。首次執行會建立虛擬環境並下載建模套件。

```bat
build.cmd
tools\compile.cmd test
tools\compile.cmd smoke
```

產物是 `dist\GeminiCursor.exe`。smoke 測試會短暫啟動程式和工作室，執行前先結束其他 Gemini cursor 實例。若已存在設定資料夾，測試略過會寫入偏好的案例。

使用 WSL 時可將原始碼留在 Linux，由同機 Windows 編譯。建置目錄預設在 `C:\tmp\GeminiCursor-build`，可用 `GEMINI_STAGE` 改為另一個 Windows 掛載目錄。可用 `PYTHON` 指定已裝好依賴的直譯器。

```bash
uv venv .venv --python 3.12
uv pip install -r tools/requirements.txt
tools/win.sh app
tools/win.sh test
tools/win.sh smoke
tools/looks.sh
/mnt/c/tmp/GeminiCursor-build/build/render.exe --audit
tools/win.sh looks
blender -b -t 2 --factory-startup --python-exit-code 1 -P tools/blend.py
blender -b -t 2 --factory-startup --python-exit-code 1 -P tools/blend.py -- cat
tools/showcase.sh
.venv/bin/python tools/cat_preview.py
.venv/bin/python tools/package.py
```

`tools/looks.sh` 生成靜態風格對照素材。渲染測試會檢查各動作在不同視角的留白、透明通道與像素預乘，並用五種高度和三種 DPI 測量拍擊落點。 `tools/win.sh looks` 會使用同一份 HLSL 產生頂點顏色，將四個 GLB 寫入 `dist/looks`。Blender 腳本會重新開啟專案並比對蒙皮和每段動作。示範影片需要 FFmpeg，游標路徑使用固定的測試資料。打包腳本只寫入本機 `dist`。
