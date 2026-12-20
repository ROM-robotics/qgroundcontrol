# $\color{#00c853}{\text{Tmuxinator ဖြင့် build QGroundControl run ရန်}}$

Repository root မှ build ထဲရှိ QGroundControl executable/AppImage ကို tmux session အတွင်း run ပါမည်။

## $\color{red}{\text{၁။ Prerequisites}}$

- `tmux`
- `tmuxinator`
- QGC build artifact

Tool များမရှိသေးလျှင် Ubuntu တွင်:

```bash
sudo apt-get update
sudo apt-get install -y tmux
gem install tmuxinator
```

## $\color{red}{\text{၂။ QGC build}}$

Release build ကို Ubuntu 22 Docker နဲ့ build ပြီးထားပါ။

```bash
cd ~/Desktop/Git/qgroundcontrol
./deploy/docker/run-docker.sh ubuntu-2204 Release
```

Manual FUSE run ကိုလည်း လိုအပ်ပါက [Ubuntu build guide](/home/mr_robot/Desktop/Git/qgroundcontrol/myanmar_guide/01_ubuntu_build.md) ကို ကြည့်ပါ။

## $\color{red}{\text{၃။ Tmuxinator ဖြင့် run}}$

**မဖြစ်မနေ repository root မှ** run ပါ။

```bash
cd ~/Desktop/Git/qgroundcontrol
tmuxinator start -p myanmar_guide/tmuxinator/tmuxinator.yml
```

Tmuxinator project file က အောက်ပါ build artifact ကို precedence အတိုင်း ရှာသည်။

1. `build/QGroundControl-x86_64.AppImage`
2. `build/Release/QGroundControl`
3. `build/AppDir/usr/bin/QGroundControl`

Docker-built `build/Release/QGroundControl` သည် host Qt runtime မရှိပါက `libQt6... not found`/exit 127 ဖြစ်နိုင်သည်။
ဒါကြောင့် Tmuxinator config က bundled runtime ပါသော AppImage ကို ပထမဆုံး run မည်။

## $\color{red}{\text{၄။ Tmux session ကို ချိတ်ခြင်း}}$

Tmuxinator run ပြီးနောက် session နာမည်က `qgc-v5-1-5` ဖြစ်သည်။

```bash
tmux attach -t qgc-v5-1-5
```

Session မှ window/pane ကို:

```text
Ctrl-b, n
```

ဖြင့် ပြောင်းနိုင်သည်။

Tmux session ကို ပိတ်လိုလျှင်:

```bash
tmux kill-session -t qgc-v5-1-5
```

## $\color{red}{\text{၅။ အမှားရှိလျှင်}}$

Artifact မတွေ့လျှင်:

```bash
find build -type f \
  \( -name 'QGroundControl' -o -name '*.AppImage' \) \
  -print
```

QGC app ကို တိုက်ရိုက် run စမ်းရန်:

```bash
./build/Release/QGroundControl
```

`Release` artifact မရှိလျှင် AppDir binary ကို:

```bash
./build/AppDir/usr/bin/QGroundControl
```

AppImage ကို run စမ်းရန်:

```bash
APPIMAGE_EXTRACT_AND_RUN=1 ./build/QGroundControl-x86_64.AppImage
```