# $\color{#00c853}{\text{Parameter tab password lock}}$

## $\color{red}{\text{Q1 လက်ခံမူ}}$

- Password ကို [VehicleConfigView.qml](/home/mr_robot/Desktop/Git/qgroundcontrol/src/Vehicle/VehicleSetup/VehicleConfigView.qml) ထဲ QML `readonly property` အဖြစ် hard-code ထားမည်။
- Password: `augustmoe`
- Dialog မေးခွန်း: `what happen in 2026 june?`
- Dialog title: `Parameter Access`
- Password မှန်လျှင်သာ Parameters panel ကို ဖွင့်မည်။
- Password မှားလျှင် panel မဖွင့်ဘဲ dialog ထဲမှာ `Incorrect password` ပြမည်။
- Cancel/close/lost access လုပ်လျှင် Parameter panel မဖွင့်မည်။
- App သို့မဟုတ် Vehicle Setup panel ပြောင်းချိန်တိုင်း `_parameterPanelUnlocked` ကို `false` ပြောင်း၍ relock မည်။
- First-run password setup flow မထည့်ရသေးပါ။
- Password ပြောင်းနိုင်သော settings/admin interface မပါဝင်ပါ။
- Password hash/salt/PBKDF2 မလိုပါ။ Q1 scope က UI-only restriction ဖြစ်သည်။
- UI-only lock ဖြစ်သောကြောင့် MAVLink console သို့မဟုတ် firmware အခြား route တွင် parameter access ကို အပြည့်အဝ ကာကွယ်ပေးမည်မဟုတ်ပါ။

## $\color{red}{\text{Q1 implementation status}}$

Hard-code password dialog gate ကို [VehicleConfigView.qml](/home/mr_robot/Desktop/Git/qgroundcontrol/src/Vehicle/VehicleSetup/VehicleConfigView.qml) တွင် ရေးပြီးပါပြီ။

- `_parameterPassword` ပေါ်တွင် `augustmoe` ကို hard-code ထားသည်။
- `_parameterPanelUnlocked` က လက်ရှိ Parameter panel unlock state ဖြစ်သည်။
- `showParametersPanel()` က unlocked မဖြစ်သေးလျှင် password dialog ကို ဖွင့်သည်။
- `showParameterPanelUnlocked()` က Password မှန်ပြီးမှ panel ကို ဖွင့်သည်။
- `relockParameterPanel()` က Summary/component/app/view/vehicle ပြောင်းလျှင် unlock state ကို ပိတ်သည်။
- Sidebar Parameter button က direct panel source မဖွင့်တော့ဘဲ `showParametersPanel()` ကို သုံးသည်။
- `what happen in 2026 june?` ဆိုသော မေးခွန်းစာသား၊ masked password field၊ `Incorrect password` error နှင့် `Ok/Cancel` buttons ပါသည်။

## $\color{red}{\text{Code ရေးမည့် အစီအစဉ်}}$

### $\color{cyan}{\text{၁။ VehicleConfigView မှာ lock state ထည့်မည်}}$

ဖိုင်: [src/Vehicle/VehicleSetup/VehicleConfigView.qml](/home/mr_robot/Desktop/Git/qgroundcontrol/src/Vehicle/VehicleSetup/VehicleConfigView.qml)

ရွေးချယ်ထားသော [showParametersPanel()](/home/mr_robot/Desktop/Git/qgroundcontrol/src/Vehicle/VehicleSetup/VehicleConfigView.qml:218) သည် Parameter panel ရှိ route အားလုံးကို တစ်နေရာတည်းမှ gate လုပ်သင့်သည်။

ထည့်ရမည့် state နှင့် functions:

```qml
readonly property string _parameterPassword: "augustmoe"
property bool _parameterPanelUnlocked: false

function showParametersPanel() {
    if (_parameterPanelUnlocked) {
        showParameterPanelUnlocked()
    } else {
        parameterPasswordDialogFactory.open()
    }
}

function showParameterPanelUnlocked() {
    _parameterPanelUnlocked = true
    showPanel(
        "parameters",
        "qrc:/qml/QGroundControl/VehicleSetup/SetupParameterEditor.qml"
    )
}

function relockParameterPanel() {
    _parameterPanelUnlocked = false
}
```

Password ကို exact, case-sensitive string comparison ပြုလုပ်မည်။ Leading/trailing space မပါကွာသည်။

### $\color{cyan}{\text{၂။ Password dialog ကို တစ်ခုတည်း အသုံးပြုမည်}}$

[QGCPopupDialogFactory.qml](/home/mr_robot/Desktop/Git/qgroundcontrol/src/QmlControls/QGCPopupDialogFactory.qml) နှင့် [QGCPopupDialog.qml](/home/mr_robot/Desktop/Git/qgroundcontrol/src/QmlControls/QGCPopupDialog.qml) ကို အသုံးပြုမည်။

Dialog ထဲတွင်:

- [QGCTextField](/home/mr_robot/Desktop/Git/qgroundcontrol/src/AppSettings/SigningKeyManager.qml:92) ကို password mask ဖြင့် ထည့်မည်။
- `echoMode: TextInput.Password`
- `inputMethodHints: Qt.ImhNoPredictiveText`
- `Ok | Cancel` buttons
- Wrong password label: `Incorrect password`
- Empty password ကို accept မလုပ်မည်။

ဥပမာ accepted handler:

```qml
onAccepted: {
    if (passwordField.text === vehicleConfigView._parameterPassword) {
        passwordField.text = ""
        incorrectPasswordLabel.visible = false
        vehicleConfigView.showParameterPanelUnlocked()
    } else {
        passwordField.text = ""
        incorrectPasswordLabel.visible = true
        preventClose = true
    }
}
```

Dialog `close` ဖြစ်သောအခါ password field ကို သန့်စင်၍ `_parameterPanelUnlocked` ကို မပြောင်းမည်။

### $\color{cyan}{\text{၃။ Parameter access route အားလုံးကို gate မလုပ်ဘဲ single function ကို သုံးမည်}}$

လက်ရှိ sidebar button:

- [Parameters button](/home/mr_robot/Desktop/Git/qgroundcontrol/src/Vehicle/VehicleSetup/VehicleConfigView.qml:556)
- MainWindow toolbar route
- [showVehicleConfigParametersPage()](/home/mr_robot/Desktop/Git/qgroundcontrol/src/MainWindow/MainWindow.qml:164)

Sidebar ရှိ direct `showPanel(...)` ကို [showParametersPanel()](/home/mr_robot/Desktop/Git/qgroundcontrol/src/Vehicle/VehicleSetup/VehicleConfigView.qml:218) ကိုသာ ခေါ်မည့်ပုံစံ ပြောင်းမည်။

```qml
onClicked: vehicleConfigView.showParametersPanel()
```

MainWindow မှ [showVehicleConfigParametersPage()](/home/mr_robot/Desktop/Git/qgroundcontrol/src/MainWindow/MainWindow.qml:164) ကလည်း `toolDrawerLoader.item.showParametersPanel()` ကို call ပြီးသားဖြစ်သဖြင့် gate ကို အတည့်အလဲ share ပေးမည်။

### $\color{cyan}{\text{၄။ App/panel ပြောင်းချိန်တိုင်း relock မည်}}$

Relock triggers:

- Summary panel သို့ ပြောင်းချိန်
- Firmware, Sensors, Radio, Optical Flow, Actuator, Safety စသော component panel ပြောင်းချိန်
- [Vehicle Setup drawer](/home/mr_robot/Desktop/Git/qgroundcontrol/src/Vehicle/VehicleSetup/VehicleConfigView.qml) ပိတ်/ဝင်ပြောင်းချိန်
- Fly, Plan, Analyze, Settings စသော [MainWindow](/home/mr_robot/Desktop/Git/qgroundcontrol/src/MainWindow/MainWindow.qml) view ပြောင်းချိန်
- Active vehicle ပြောင်းချိန်
- App restart

Relock logic အတွက် [showSummaryPanel()](/home/mr_robot/Desktop/Git/qgroundcontrol/src/Vehicle/VehicleSetup/VehicleConfigView.qml:146), `_navigateToComponent(...)`, `showPanel(...)` နှင့် drawer/view close handling တို့ကို အသုံးပြုမည်။

`showPanel(specialName, qmlSource)` အတွင်း:

```qml
function showPanel(specialName, qmlSource) {
    if (specialName !== "parameters") {
        relockParameterPanel()
    }
    if (mainWindow.allowViewSwitch()) {
        _selectedSpecial = specialName
        _selectedComponentIndex = -1
        _selectedSectionIndex = -1
        panelLoader.setSource(qmlSource)
    }
}
```

Component navigation မှ panelLoader ကို တိုက်ရိုက်ပြောင်းသည့်အတွက် `_navigateToComponent(...)` အစောပိုင်းတွင်လည်း `relockParameterPanel()` ကို ခေါ်သင့်သည်။

### $\color{cyan}{\text{၅။ Dialog behavior}}$

- Password ကို masked input ဖြင့် ပြမည်။
- Password မှန်လျှင် Parameter panel တွင် `_parameterPanelUnlocked = true` ဖြစ်မည်။
- Password မှားလျှင် dialog ကို ပိတ်မထားဘဲ error ပြမည်။
- Cancel/close ဖြစ်လျှင် Parameter panel မဖွင့်မည်။
- Relock ပြီးနောက် နောက်တစ်ကြိမ် Parameter ဖွင့်လျှင် dialog ကို ပြန်ဖွင့်မည်။
- App restart ဖြစ်လျှင် `_parameterPanelUnlocked` ကို false အတိုင်း reset ဖြစ်မည်။

## $\color{red}{\text{Testing plan}}$

- Correct password `augustmoe`: Parameter panel ဖွင့်သည်။
- Wrong password: Parameter panel မဖွင့်ဘဲ `Incorrect password` ပြသည်။
- Case မတူသော password: reject ဖြစ်သည်။
- Leading/trailing space ပါသော password: reject ဖြစ်သည်။
- Empty password: reject ဖြစ်သည်။
- Cancel/close: Parameter panel မဖွင့်ဘဲ unlock state မပြောင်းသည်။
- Parameter sidebar button: password dialog ကို ဖွင့်သည်။
- Toolbar/MainWindow Parameter route: တူညီသော dialog gate ကို သုံးသည်။
- Summary/component panel ပြောင်းချိန်: relock ဖြစ်ပြီး password ပြန်မေးသည်။
- Main view ပြောင်းချိန်: relock ဖြစ်သည်။
- Active vehicle ပြောင်းချိန်: relock ဖြစ်သည်။
- App restart: relock ဖြစ်သည်။
