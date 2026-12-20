# $\color{#00c853}{\text{iPad/iOS app build ရန်}}$

iPad နှင့် iPhone သုံး iOS app ကို macOS host ပေါ်တွင်သာ build ရပါမည်။
Linux Docker၊ Windows၊ သို့မဟုတ် non-macOS environment များမှ iOS SDK ကို build မရနိုင်ပါ။

လက်ရှိ QGroundControl documentation အရ iOS build က theoretical possibility တစ်ခုသာ ဖြစ်ပြီး
standard supported build မဟုတ်တော့ပါ ။ Repository တွင် iOS workflow ကို လက်ရှိ စမ်းသပ်ထားသော်လည်း
release/build ဆောင်ရွက်ရာတွင် Xcode signing နှင့် Apple Developer account လိုအပ်နိုင်သည်။

## $\color{red}{\text{၁ ။ macOS Prerequisites}}$

လိုအပ်သည်များ:

- macOS
- Xcode
- Apple Developer account သို့မဟုတ် local unsigned build
- CMake 3.25 နှင့်အထက်
- Ninja
- Qt desktop macOS component
- Qt iOS component
- QGroundControl source code

macOS dependencies ကို repository အတွင်း script ဖြင့် install လုပ်နိုင်သည်။

```bash
cd ~/Desktop/Git/qgroundcontrol
python3 tools/setup/install_dependencies --platform macos
```

## $\color{red}{\text{၂ ။ Qt setup}}$

Qt installer ကို Custom Installation ဖြင့် အသုံးပြုပါ။

1. Qt ၏ macOS desktop component ကို install ပါ။
2. Qt ၏ iOS component ကို install ပါ။
3. Additional Libraries ကိုလည်း လိုအပ်သလို install ပါ။
4. iOS build အတွက် Qt host tools ထဲက macOS desktop Qt ကိုလည်း သိမ်းထားရမည်။

Qt အောက်ကသာ `QT_ROOT_DIR` နဲ့ `QT_HOST_PATH` ကို သတ်မှတ်ပါ။

ဥပမာ:

```bash
export QT_ROOT_DIR="$HOME/Qt/6.10.1/ios"
export QT_HOST_PATH="$HOME/Qt/6.10.1/macos"
```

Install လုပ်ထားသော Qt နမူနာ version နဲ့ folder name ကို အတိအကျ ပြောင်းသုံးရန် လိုသည်။
Folder name က Qt version မတူသလို `ios_arm64_v8a` သို့မဟုတ် `ios` အနေနဲ့လည်း ရှိနိုင်သည်။

## $\color{red}{\text{၃ ။ CMake iOS build}}$

Repository root မှ configure/build လုပ်ပါ။

```bash
cmake --preset iOS \
  -DQT_HOST_PATH="$QT_HOST_PATH" \
  -DQt6LinguistTools_DIR="$QT_HOST_PATH/lib/cmake/Qt6LinguistTools" \
  -DCMAKE_OSX_ARCHITECTURES=arm64

cmake --build --preset iOS
```

Unsigned/device build ဖြင့် build လုပ်မည်ဆိုလျှင် Xcode project/provisioning settings ကို Xcode တွင်လည်း
စစ်ဆေးရမည်။

## $\color{red}{\text{၄ ။ Build artifact}}$

iOS build ရလျှင် `.app` bundle ကို များသောအားဖြင့် အောက်ပါနေရာတွင် တွေ့နိုင်သည်။

```text
build/iOS/Release/QGroundControl.app
```

Actual output folder က CMake/Ninja multi-config ပြင်ဆင်မှုအလိုက် `build/iOS/Release/` သို့မဟုတ်
`build/iOS/` အောက်မှာ ဖြစ်နိုင်သည်။

```bash
find build/iOS -type d -name '*.app'
```

## $\color{red}{\text{၅ ။ Signing}}$

App Store၊ iPad အတွက် signed `.ipa` ထုတ်လိုပါက အောက်ပါများ လိုအပ်သည်။

- Apple Developer account
- Bundle identifier
- Signing Certificate
- Provisioning Profile
- Xcode ကို Apple account ဖြင့် login ပြုလုပ်ထားခြင်း

Unsigned `.app` က Xcode simulator သို့မဟုတ် local build testing အတွက်သာ အသုံးပြုနိုင်မည်။
Physical iPad သို့ install လိုက်ပါက signing/provisioning မရှိလျှင် မဖြစ်နိုင်ပါ။

## $\color{red}{\text{၆ ။ ပြသနာရှိရင်}}$

- `QT_HOST_PATH` က macOS desktop Qt ကို ညွှန်ရန်လိုသည်။
- `QT_ROOT_DIR` က iOS Qt arm64 component ကို ညွှန်ရန်လိုသည်။
- Xcode တွင် iOS deployment target၊ signing team၊ bundle ID ကို စစ်ပါ။
- iOS workflow ရှာဖွေရန်: `.github/workflows/ios.yml`