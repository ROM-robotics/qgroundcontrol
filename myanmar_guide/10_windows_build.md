# $\color{#00c853}{\text{Windows Build ရန် (Native)}}$

QGroundControl Windows build ကို **Windows machine ပေါ်မှာ native** build လုပ်ရပါသည်။
Linux/Windows Docker container ထဲမှ Windows `.exe`/installer ကို build မရပါ (Windows toolchain + Qt Windows kit လိုအပ်သည်)။

> CI reference: `.github/workflows/windows.yml`  
> Installer packaging: `deploy/windows/nullsoft_installer.nsi` (NSIS)

## $\color{red}{\text{၁ ။ Prerequisites}}$

- Windows 10/11 (x64)
- Git
- Python 3
- Visual Studio 2022 Build Tools / Visual Studio 2022 (MSVC v143, Desktop C++ workload)
- CMake + Ninja (MSVC developer environment သို့မဟုတ် PATH ထဲရှိရန်)
- Qt 6 (repo က လက်ရှိသုံးနေတဲ့ version: `6.11.1`, modules ကို `.github/build-config.json` ထဲက `qt.modules` နဲ့ ကိုက်ပါစေ)
- NSIS (`makensis`) — installer `.exe` ထုတ်ချင်မှ လိုအပ်
- GStreamer (video streaming ပါစေချင်ရင်) — Windows x64 AMD64 မှာပဲ supported

## $\color{red}{\text{၂ ။ Source ရယူရန်}}$

```powershell
git clone https://github.com/mavlink/qgroundcontrol.git
cd qgroundcontrol
git submodule update --init --recursive
```

## $\color{red}{\text{၃ ။ Dependencies ထည့်ရန် (script သုံး)}}$

PowerShell ကို Administrator အနေနဲ့ ဖွင့်ပြီး repo root မှ run ပါ:

```powershell
python tools/setup/install_dependencies --platform windows --msvc --nsis
```

ဒီ script က (လိုအပ်သလို) Visual Studio Build Tools/VCTools, NSIS, GStreamer ကို ထည့်ပေးပါသည်။
GStreamer မလိုချင်ရင်:

```powershell
python tools/setup/install_dependencies --platform windows --msvc --nsis --skip-gstreamer
```

GStreamer ကို သီးသန့် version သတ်မှတ်ချင်ရင်:

```powershell
python tools/setup/install_dependencies --platform windows --gstreamer-version 1.28.4
```

> မှတ်ချက်: Windows GStreamer install လုပ်လို့ရတာ AMD64 ပဲ ဖြစ်ပါတယ် (`PROCESSOR_ARCHITECTURE=AMD64`).

## $\color{red}{\text{၄ ။ Qt ထည့်ရန်}}$

`aqtinstall` သုံးပြီး Qt ကို install လုပ်နိုင်ပါတယ် (repo helper):

```powershell
python -m pip install aqtinstall
python tools/setup/install_qt.py install `
  --version 6.11.1 `
  --host windows `
  --arch win64_msvc2022_64 `
  --outdir C:\Qt `
  --modules qtcharts qtlocation qtpositioning qtspeech qt5compat qtmultimedia qtserialport qtimageformats qtshadertools qtconnectivity qtquick3d qtsensors qtscxml
```

Install ပြီးရင် `qt-cmake` path ကို သုံးပါ (ဥပမာ):

```powershell
$env:QT_ROOT_DIR = "C:\Qt\6.11.1\msvc2022_64"
$env:PATH = "$env:QT_ROOT_DIR\bin;$env:PATH"
```

> Qt modules/version ကို `.github/build-config.json` နဲ့ ကိုက်ညီအောင် စစ်ပါ။ CI က `build-config.json` ကို source of truth အဖြစ် သုံးပါတယ်။

## $\color{red}{\text{၅ ။ Build (Release)}}$

MSVC environment ကို load လုပ်ထားတဲ့ shell (ဥပမာ "x64 Native Tools Command Prompt for VS 2022" သို့မဟုတ် Developer PowerShell) မှာ run ပါ:

```powershell
cmake -S . -B build -G Ninja `
  -DCMAKE_BUILD_TYPE=Release `
  -DQGC_STABLE_BUILD=ON

cmake --build build --target all --config Release --parallel
```

`qt-cmake` သုံးချင်ရင်:

```powershell
& "$env:QT_ROOT_DIR\bin\qt-cmake.bat" -S . -B build -G Ninja `
  -DCMAKE_BUILD_TYPE=Release `
  -DQGC_STABLE_BUILD=ON

cmake --build build --target all --config Release --parallel
```

Build output (exe) ကို အများအားဖြင့် `build\Release\QGroundControl.exe` (multi-config/CI layout) သို့မဟုတ် `build\` အောက်မှာ တွေ့နိုင်ပါတယ်။

## $\color{red}{\text{၆ ။ NSIS Installer ထုတ်ရန်}}$

NSIS (`makensis`) PATH ထဲရှိရမယ်။ ပြီးရင်:

```powershell
cmake --install build --config Release
```

Windows မှာ install step က NSIS installer ကို generate လုပ်ဖို့ `cmake/install/CreateWinInstaller.cmake` ကို ခေါ်ပါတယ်။
Installer script က `deploy/windows/nullsoft_installer.nsi` ဖြစ်ပြီး output ကို build dir ထဲ ထုတ်ပေးပါတယ် (ဥပမာ `QGroundControl-installer-AMD64.exe`).

## $\color{red}{\text{၇ ။ GStreamer note}}$

- GStreamer ပါတဲ့ build အတွက် GStreamer runtime/bin path ကို PATH ထဲ ရှိနေစေရပါမယ် (ဥပမာ `C:\gstreamer\1.0\msvc_x86_64\bin`).
- GStreamer မလိုချင်ရင် configure မှာ `-DQGC_ENABLE_GST_VIDEOSTREAMING=OFF` ထည့်နိုင်ပါတယ်။
- `install_dependencies --platform windows` က default အနေနဲ့ GStreamer ကို ထည့်ကြိုးစားပါသည် (AMD64 only)။

## $\color{red}{\text{၈ ။ ARM64 (native / cross) — မှတ်ချက်}}$

CI မှာ Windows ARM64 build matrix ရှိပါတယ်:
- `win64_msvc2022_arm64` (native ARM64 runner)
- `win64_msvc2022_arm64_cross_compiled` (x64 host မှ ARM64 cross build, installer packaging ကို skip)

Local မှာ ARM64 cross build လုပ်မယ်ဆိုရင် host Qt (x64) + target Qt (arm64 cross-compiled) နှစ်ခုလုံး လိုပြီး CMake configure မှာ `-DQT_HOST_PATH=<host-qt-root>` ပေးရပါမယ်။ အသေးစိတ်ကို `.github/workflows/windows.yml` နဲ့ `.github/actions/build-setup/action.yml` ကို ကိုးကားပါ။

## $\color{red}{\text{၉ ။ အမြန်စစ် checklist}}$

```powershell
# stable build ဖြစ်/မဖြစ်
Select-String -Path build\CMakeCache.txt -Pattern '^QGC_STABLE_BUILD'
```

မျှော်လင့်ရင်:

```text
QGC_STABLE_BUILD:BOOL=ON
```

## $\color{red}{\text{၁၀ ။ Troubleshooting}}$

- **MSVC compiler မတွေ့**: "x64 Native Tools Command Prompt for VS 2022" / Developer PowerShell ကနေ run ပါ၊ သို့မဟုတ် `--msvc` နဲ့ dependencies install ပါ။
- **Qt/Moc/CMake ဆိုင်ရာ error**: `QT_ROOT_DIR`/PATH မှန်မမှန် စစ်ပါ (`$env:QT_ROOT_DIR\bin\qt-cmake.bat`).
- **makensis မတွေ့**: NSIS install လုပ်ပါ သို့မဟုတ် `install_dependencies --platform windows --nsis` ပြန် run ပါ။
- **GStreamer runtime dll မတွေ့**: `C:\gstreamer\1.0\msvc_x86_64\bin` ကို PATH ထဲ ထည့်ပါ။
- **Build config/version မကိုက်**: `.github/build-config.json` (Qt/GStreamer versions) ကို ကိုးကားပါ။
