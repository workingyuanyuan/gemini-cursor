# Gemini cursor

讓桌面角色跟著滑鼠移動。預設的 **星萌貓** 會伸爪拍向點擊處。**大肥魚** 是以 DeepSeek 動漫形象設計的 2D 同人角色，會歪頭看著游標、拍出水花、追泡泡，累了就捲起鯨尾睡覺。**白龍** 可以在 2D 人形和 3D 龍形之間切換。另有四款 Gemini 人形可選。互動方式參考 [Cat Cursor](https://cat-cursor-xi.vercel.app/)。

[看大肥魚的 16 組動作](docs/DeepSeek.mp4)　·　[看星萌貓的拍擊和慢動作](docs/GeminiCat.mp4)

## 使用

在 Windows x64 上開啟 `GeminiCursor.exe`。執行檔內含 2D 原畫、3D 模型、動畫、著色器、圖示和五個音效。保留系統原有的滑鼠指標和點擊位置，透明視窗可點擊穿透。程式不需安裝，也不會新增開機啟動項目。

再開一次，或按兩下系統匣圖示，就能使用工作室。首次使用預設顯示星萌貓，升級時保留先前在風格選單選定的造型。程式會記住風格、高度、音效與全螢幕設定，音效預設關閉。游標移入工作室時，桌面角色會暫時隱藏。關閉工作室後，從系統匣的右鍵選單選擇「結束」才會退出程式。

在工作室按 **6** 就能換成大肥魚，按 **5** 換回星萌貓。也可以點左上角的風格名稱，或在系統匣的右鍵選單開啟「角色風格」。展開「其他」後，可按 **1 至 4** 選擇 Gemini 人形。按 **Esc** 可逐層收起選單。

選好大肥魚後，在預覽區上方的「表情」切換 **自信叉腰**（預設）或 **開心笑臉**。笑臉版待機時會張嘴笑，雙手收在胸前。也可以從系統匣的「角色風格」直接選擇。程式會記住選擇，桌面、試玩和匯出的 PNG 都會套用同一款表情。

![工作室中的大肥魚選用開心笑臉](docs/Studio.png)

### 白龍的兩種形態

工作室和系統匣的角色選單都只有一個「白龍」。在工作室按 **7** 就能選取。第一次選白龍時會顯示龍形，之後會記住上次的形態。舊版已選用的白龍也會保留原形態。

在動作圖鑑或游標試玩的預覽區上方，用「形態」切換 **人形** 或 **龍形**。兩種形態各有 16 組動作，桌面和匯出都會套用當前選擇。

- **龍形**待機時坐著抬起一隻前爪，移動時會踏步、拍翅、甩尾。按左右鍵會伸出對應的前爪，按中鍵會雙爪撲下。連按兩下會連拍。在動作圖鑑中拖曳可旋轉視角，按 **B** 可查看骨架。
- **人形**左鍵拍出星光，右鍵眨眼重拍，中鍵展翼躍起。連按兩下左鍵會連拍後歡呼，按住拖曳會追星。

![白龍的形態切換與動作圖鑑](docs/WhiteDragon.png)

### 大肥魚的互動

| 操作 | 動作 |
| --- | --- |
| 移動滑鼠 | 朝行進方向散步或快跑，向上走會看見背影，停下時轉回正面 |
| 左鍵 | 朝按下的位置快速拍出水花 |
| 右鍵 | 眨眼重拍，身體和鯨尾跟著回彈 |
| 中鍵 | 叉腰跳起擺出「最強」姿勢 |
| 連按兩下左鍵 | 連拍兩下再舉手歡呼。開啟音效可聽見水泡聲 |
| 按住左鍵拖曳、滾動滾輪 | 追泡泡、順著滾輪方向翻滾 |
| 來回晃動滑鼠 | 輕晃會轉身，快速大幅甩動會出現蚊香眼 |
| 游標忙碌、靜置 | 歪頭想一想。靜置約 4 秒坐下、12 秒打盹、22 秒蜷睡 |

兩種表情都會用靠近游標的手拍擊。按下約 67 毫秒後，小拳頭會在按下的位置短暫停住，再彈回來。靠近螢幕邊緣時會縮短距離。開啟音效後，每次拍擊都能聽見和星萌貓一樣的拍打聲。

### 其他角色和工作室操作

<details>
<summary>角色、形態與尺寸對照</summary>

| 其他選單內的按鍵 | 風格 | 特徵 |
| --- | --- | --- |
| 1 | 柔光插畫 | 藍紫漸層、柔光與淡色輪廓 |
| 2 | 奶霜公仔 | 柔霧色彩與圓潤的大頭比例 |
| 3 | 星彩動畫 | 明暗分層、彩色高光與細描邊 |
| 4 | 平塗貼紙 | 大頭小身、平塗色塊與白色外框 |

![星萌貓、大肥魚、白龍兩種形態與四款 Gemini 人形的小尺寸對照](docs/Looks.png)

</details>

按左鍵或右鍵，星萌貓會用畫面同側的前掌拍向游標。按中鍵會雙爪撲下。按兩下左鍵會連拍。貓先抬掌，約 67 毫秒後前掌壓向按下的位置，短暫停住再回彈。螢幕邊緣空間不足時會縮短撲擊距離。拍擊只移動桌面角色，其他視窗照常接收點擊。

按 **P** 進入游標試玩。圖鑑支援滾輪縮放、空白鍵播放、左右鍵逐格移動。3D 造型另支援拖曳旋轉和 **B** 顯示骨架。**Ctrl+S** 可儲存一張透明 PNG。**Ctrl+Shift+S** 將所選動作以 30 fps 輸出成一張透明序列圖。每格 256 像素，每列 10 格。匯出使用固定取景，保留風格和 3D 攝影角度。

所有手勢、鍵盤操作和移除方式見 [使用說明](docs/Guide.txt)。支援 `GeminiCursor.exe --studio` 及 `GeminiCursor.exe --exit`。只有偏好設定會寫入 `%LOCALAPPDATA%\Gemini cursor\preferences.ini`。滑鼠輸入只用於即時動作，不寫入檔案。

## 造型與動作

白龍的 [Q 版人形](art/WhiteDragon-2D-chibi.png)由 [Direct2D](src/dragon.cpp) 繪製。[小白龍](art/WhiteDragon-chibi.png)的[四足模型](tools/dragon.py)從後頸、胸口到腹部採用連續曲面。龍形沿用星萌貓的步態和前爪定位，另以兩對關節控制翅膀的展開和收攏。兩種形態共用彎角、呆毛、紫眼和單側編結。

大肥魚參考使用者提供的 ZipZipPipe 系列立繪與表情貼圖，保留鉤形呆毛、橫伸的鰭耳、藍色蝴蝶結、漸層髮尾及雙葉鯨尾。用 ImageGen 製作[正面原畫](art/DeepSeek.png)、[轉身](art/DeepSeek-turn.png)和[休息](art/DeepSeek-rest.png)，並保存[繪圖提示詞](art/deepseek-prompts.txt)。[2D 繪製程式](src/whale.cpp) 以 Direct2D 分層繪製，依照動作控制關節、視線、表情、頭髮和尾巴。坐姿、睡姿和轉身使用獨立畫格。歡呼的水泡聲以 Sound 生成。

星萌貓保留粉金眼圈和一顆白色四芒星，只有尾巴從靛藍漸變成淡紫。人形款以兩張表情貼圖的比例、異色瞳、四芒星髮夾和全身圖的深藍星飾裙為主。用內建 ImageGen 製作 [Q 版三視圖](art/Gemini-turnaround.png)，並保留[繪圖提示詞](art/turnaround-prompt.txt)。角色由曲線、旋轉面和三角網格建立，頂點最多有四個骨骼權重。原始短音效以 Sound 生成。貓掌聲由原點擊聲疊合降調音軌並縮短尾音。

- [WhiteDragon.blend](models/WhiteDragon.blend) 和 [WhiteDragon.glb](models/WhiteDragon.glb) 含 30 個關節和 16 組動作，可分別調整翼根、翼尖和六節龍尾。
- [GeminiCat.blend](models/GeminiCat.blend) 和 [GeminiCat.glb](models/GeminiCat.glb) 含 26 根骨骼和 16 組貓咪動作。左右前掌各有一個定位點。桌面和試玩模式用投影後的掌心位置對準按下時的座標，雙爪以中點對準。
- [Gemini.blend](models/Gemini.blend) 含 49 根骨骼與 16 個可編輯動作。Blender 5.3 的 Layout 可看頂點顏色，Animation 可選取動作與骨骼。
- [Gemini.glb](models/Gemini.glb) 是原始骨架、動作與頂點色。另可產生四款 GLB，各自保留材質顏色、頭身比例與完整動作。它們使用 `KHR_materials_unlit`，將靜止姿勢的光色寫入頂點。Windows 中的動態高光、輪廓、地面影子與星光特效需要即時著色器。
- 桌面版使用 Direct3D 11 繪製，失去硬體加速時可使用 WARP。工作室和桌面版共用繪製流程。小圖最高每像素取樣 16 次。小尺寸下會簡化細碎飾品。

![骨架顯示](docs/Skeleton.png)

## 從原始碼建置

Windows 使用 x64 Python 3.12 至 3.14、Python Launcher、Visual Studio 2022 的 C++ 桌面開發工具與含 FXC 的 Windows SDK。於專案根目錄執行下列命令。首次執行會建立虛擬環境並下載建模套件。

```bat
build.cmd
tools\compile.cmd test
tools\compile.cmd smoke
```

產物是 `dist\GeminiCursor.exe`。smoke 測試會短暫啟動程式和工作室，執行前先結束其他 Gemini cursor 實例。測試會在暫存資料夾驗證設定的儲存與重新載入，不影響平常使用的偏好設定。Windows 回報使用者不在場時，測試檢查桌寵隱藏狀態，略過可見視窗尺寸檢查。

使用 WSL 時可將原始碼留在 Linux，由同機 Windows 編譯。建置目錄預設在 `C:\tmp\GeminiCursor-build`，可用 `GEMINI_STAGE` 改為另一個 Windows 掛載目錄。可用 `PYTHON` 指定已裝好依賴的直譯器。

```bash
uv venv .venv --python 3.12
uv pip install -r tools/requirements.txt
tools/win.sh app
tools/win.sh test
tools/win.sh smoke
tools/looks.sh
tools/win.sh studio
/mnt/c/tmp/GeminiCursor-build/build/render.exe --audit
tools/win.sh looks
blender -b -t 2 --factory-startup --python-exit-code 1 -P tools/blend.py
blender -b -t 2 --factory-startup --python-exit-code 1 -P tools/blend.py -- cat
blender -b -t 2 --factory-startup --python-exit-code 1 -P tools/blend.py -- dragon
tools/showcase.sh
.venv/bin/python tools/cat_preview.py
.venv/bin/python tools/whale_preview.py
.venv/bin/python tools/package.py
```

`tools/looks.sh` 會建置渲染測試並生成八款造型的對照素材。渲染測試會檢查各動作在不同視角的留白、透明通道與像素預乘，並用五種高度和三種 DPI 測量拍擊落點。 `tools/win.sh looks` 會使用同一份 HLSL 產生頂點顏色，將四個 GLB 寫入 `dist/looks`。Blender 腳本會重新開啟專案並比對蒙皮和每段動作。示範影片需要 FFmpeg，游標路徑使用固定的測試資料。打包腳本只寫入本機 `dist`。

`tools/whale_preview.py` 使用 `render.exe` 和 `studio-test.exe` 產生示範短片和 `dist/DeepSeek-2D.zip`。字幕取用 Windows 的微軟正黑體與 Segoe UI。素材包包含每個動作的透明單格和序列圖，附上影格數與播放方式。
