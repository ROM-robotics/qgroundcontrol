# $\color{#00c853}{\text{QGroundControl (QGC) Telemetry Link vs RC Radio Link}}$

**QGroundControl (QGC) Telemetry Link** နဲ့ **Drone မောင်းတဲ့ RC Radio Link** နှစ်ခုဟာ Drone system ထဲမှာ **ရည်ရွယ်ချက် (Role)** နဲ့ **အလုပ်လုပ်ပုံ (Data Flow)** မတူညီတဲ့ communication link နှစ်ခု ဖြစ်ပါတယ်။ ခွဲခြားပြီး အလွယ်တကူ နားလည်နိုင်အောင် ကြည့်ရအောင်-

### $\color{cyan}{\text{1. အဓိက ခြားနားချက်များ}}$

| နှိုင်းယှဉ်ချက် | QGroundControl Telemetry Link | RC Radio Link (Control Link) |
| :--- | :--- | :--- |
| **အဓိက အလုပ်** | Mission plan တင်ခြင်း၊ Parameter ချိန်ခြင်း၊ Flight data/status ကြည့်ခြင်း (GPS, Battery, Mode, Warnings) | လက်ကိုင် Transmitter (RC) က stick/switch input တွေကို Drone ဆီ ပို့ခြင်း |
| **Data လမ်းကြောင်း** | **Bi-directional (နှစ်လမ်းသွား)** — QGC ကနေ command/mission ပို့ပြီး Drone ကနေ telemetry ပြန်ပို့တယ် | အဓိက **Control uplink** (RC → Drone) ဖြစ်ပြီး ခေတ်မီစနစ်တွေမှာ telemetry downlink (Drone → RC) ပါ ပြန်ပို့နိုင်တယ် |
| **Protocol / Format** | **MAVLink** (PX4 / ArduPilot နဲ့ ချိတ်ဆက်တဲ့ data protocol) | RC protocols (ဥပမာ - ExpressLRS/CRSF, Ghost, SBUS စသည်) |
| **အသုံးပြုတဲ့ Hardware** | SiK Telemetry Radio (915/433/868 MHz), Wi-Fi, USB, ဒါမှမဟုတ် Companion link (USB/Wi-Fi/Serial မှတစ်ဆင့် PC/Tablet/Phone) | RC Transmitter + Receiver (ဥပမာ - ELRS, Crossfire စသည်) |

---

### $\color{cyan}{\text{2. ဘယ်လို အလုပ်တွဲလုပ်ကြလဲ}}$

* **RC Radio Link က "လက်နဲ့ တိုက်ရိုက်မောင်း/ထိန်းချုပ်တဲ့ လမ်းကြောင်း" ပါ:** ကိုယ်တိုင် stick ထိုးမောင်းတာ၊ flight mode ပြောင်းတာ၊ fail-safe / RTL ခလုတ်နှိပ်တာတွေက RC link ကနေ အမြန်ဆုံးနဲ့ တိုက်ရိုက်သွားပါတယ်။
* **QGroundControl Telemetry Link က "Mission & Monitoring လမ်းကြောင်း" ပါ:** မြေပုံပေါ်မှာ waypoint mission ဆွဲပြီး upload တင်တာ၊ PID/parameters ချိန်တာ၊ live attitude/GPS/battery/health တွေကို screen ပေါ်မှာ အသေးစိတ် ကြည့်တာ၊ log တွေ ကြည့်တာတွေအတွက် သုံးပါတယ်။

---

### $\color{cyan}{\text{3. မှတ်သားစရာ အချက်အချို့}}$

* **Telemetry Link ပြတ်သွားရင် ဘာဖြစ်မလဲ:** QGC မှာ signal ပြတ်ပြီး map/data update မရတော့ပေမဲ့ RC link ကောင်းနေရင် Drone ကို ဆက်ထိန်းချုပ်လို့ ရပါတယ် (သို့မဟုတ် autopilot မှာ telemetry-loss fail-safe ချိန်ထားရင် အဲဒီအတိုင်း လုပ်ဆောင်ပါတယ်)။
* **RC Link ပြတ်သွားရင် ဘာဖြစ်မလဲ:** Manual stick control ပြတ်သွားတဲ့အတွက် အန္တရာယ်အများဆုံး အခြေအနေ ဖြစ်နိုင်ပြီး RC Fail-Safe (RTL, Land, Hold စသည်) ကို သေချာ စမ်းသပ်ချိန်ညှိထားရပါတယ်။
* **Link တစ်ခုတည်း ပေါင်းသုံးနိုင်လား:** ဟုတ်ကဲ့ — ဥပမာ **ExpressLRS (ELRS)** ဒါမှမဟုတ် **mLRS** လို စနစ်တွေမှာ MAVLink telemetry ကို RC link ကနေတစ်ဆင့် TX module / USB / Wi-Fi Backpack ကနေ QGroundControl ဆီ ပို့လို့ရတဲ့ setup မျိုးလည်း ရှိပါတယ်။ ဒါပေမဲ့ range/bandwidth/reliability လိုအပ်ချက်အရ mission critical ဖြစ်တဲ့အခါ သီးသန့် telemetry radio နဲ့ RC link ခွဲသုံးတာ ပိုရှင်းလင်းပါတယ်။