# دليل الفريق: إزاي الأجزاء تشتغل مع بعض

ده دليل الدمج السريع؛ تفاصيل الذاكرة موجودة في `docs/SHM_DESIGN.md`، وتجهيز الأدوات في `README.md`.
المتاح دلوقتي هو العقود المشتركة، ومحاكاة `shm_mock_core`، ومكتبة `Dear ImGui`. باقي الأجزاء تحت دي خريطة التسليم المطلوبة، ولسه مش تطبيق مكتمل.

## 1. الفكرة الكبيرة: واجهة واحدة للنظامين — `Architecture Overview`

النظامين `System A (Sockets)` و`System B (Shared Memory)` هينفّذوا نفس الكلاس المجرد `ChatBackend` من `common/ChatBackend.h`.
واجهة `GUI` هتنادي نفس دوال الدخول والإرسال والخروج، وتستقبل نفس الأحداث في الحالتين.
اختيار النظام بيغيّر كائن `Backend` بس؛ رسم الشاشات مش محتاج يعرف تفاصيل الشبكة أو الذاكرة.

```mermaid
flowchart TD
    GUI["Dear ImGui (GUI)"] --> API["ChatBackend Interface"]
    API --> SOCKET["SocketBackend (TCP Client)"]
    SOCKET <-->|TCP| SERVER["TCP Server"]
    API --> SHARED["SharedMemBackend"]
    SHARED <--> SESSION["shm_session"]
    SESSION <--> CORE["shm_core"]
    CORE <--> MEMORY["Win32 File Mapping"]
```

## 2. القواعد المشتركة والتسليم الموحد — `Shared Contracts & Deliverables`

### مصدر الحقيقة

نستخدم تعريفات `common/common.h` وواجهة `common/ChatBackend.h` مباشرة، من غير نسخ محلية مختلفة.
الجدول ده مطابق للكود الحالي على `dev`:

| التعريف | قيمته أو دوره |
|---|---|
| `ChatMessage` | المرسل في `sender`، والنص في `text`، والوقت في `timestamp` من نوع `int64_t`. |
| `MAX_USERS = 8` | أقصى عدد مستخدمين. |
| `MAX_USERNAME = 32` | سعة الاسم بالبايت، شاملة نهاية النص؛ الاسم لحد 31 بايت. |
| `MAX_MSG_LEN = 256` | سعة النص بالبايت؛ النص المنتهي بـ`NUL` لحد 255 بايت. |
| `DEFAULT_PORT = 5050` | المنفذ الافتراضي للشبكة. |
| `DEFAULT_HOST = "127.0.0.1"` | الاتصال بنفس الجهاز افتراضيًا. |

القيم `MAX_MSG_LEN = 512` و`DEFAULT_PORT = 54000` مش معتمدة في النسخة الحالية.
تغييرهم محتاج تحديث مشترك وتجربة النظامين؛ خصوصًا إن حجم الرسالة بيأثر على شكل `Shared Memory` وتوافق `SHM_VERSION`.

الأطوال بالبايت، فالحرف العربي في `UTF-8` ممكن ياخد أكتر من بايت. نرفض النص الزائد برسالة واضحة؛ مانقطعش حرف في النص.
وحدة `timestamp` لازم تتثبت بين الفريقين؛ نوع الحقل لوحده مش بيحدد الوحدة أو بداية حساب الوقت.

### واجهة التشغيل والأحداث

| الدالة | استخدامها من الواجهة |
|---|---|
| `connectToChat(username, host, port)` | محاولة الدخول، والنتيجة `bool`. تنفيذ الذاكرة مش محتاج عنوان الشبكة. |
| `sendMessage(text)` | طلب إرسال النص؛ النتيجة `void`، والأخطاء بتوصل من `onError`. |
| `disconnect()` | إنهاء الاتصال وإيقاف شغل الاستقبال بشكل منظم. |

| الحدث | البيانات | تعمل بيه إيه؟ |
|---|---|---|
| `onMessageReceived` | `const ChatMessage&` | تنسخ الرسالة لطابور العرض. |
| `onUsersUpdated` | `const std::vector<std::string>&` | تنسخ قائمة المتصلين وتستبدل المعروضة. |
| `onError` | `const std::string&` | تعرض سبب الفشل بشكل مفهوم. |
| `onDisconnected` | مفيش بيانات | تحدّث حالة الاتصال وترجع لشاشة الدخول. |

الأحداث ممكن تيجي من خيط خلفي؛ مراجع البيانات صالحة وقت الاستدعاء بس، فلازم ناخد نسخة.
نتفق إن نجاح الدخول معناه قبول المستخدم فعلًا، وإن رسالة المرسل ترجع له مرة واحدة من `Backend`، عشان العرض مايتكررش.

### خريطة التسليم والفروع

دي أسماء فروع مقترحة وحدود دمج، مش تقسيمة يومية للأشخاص. فريق الذاكرة عبد الرحمن وأحمد، وفريق الشبكة آلاء وبسملة، والواجهة مع رضوى.

| الفرع `Branch` | ملفات التسليم `Files to Deliver` | طريقة الدمج `How It Integrates` |
|---|---|---|
| `feature/shm-core` | `shm/shm_core_win.cpp` وإعداد بنائه | نفس الدوال الثمانية الموجودة في `shm/shm_core.h`. |
| `feature/shm-session` | `shm/shm_session.h` و`shm/shm_session.cpp` و`shm/SharedMemBackend.h` و`shm/SharedMemBackend.cpp` | طبقة جلسة فوق العقد، وواجهة موحدة من `ChatBackend`. |
| `feature/socket-server` | `socket/server.cpp` وإعداد بنائه | برنامج مستقل يطبق الاتفاق في `docs/PROTOCOL.md`. |
| `feature/socket-client` | `socket/SocketBackend.h` و`socket/SocketBackend.cpp` | عميل يطبق `ChatBackend` ونفس اتفاق الشبكة. |
| `feature/gui` | `gui/main.cpp` و`gui/CMakeLists.txt` وملفات الشاشات اللازمة | يعتمد على `ChatBackend` ويختار التنفيذ عند التشغيل. |
| `dev` | العقود المشتركة والتوثيق وإعدادات البناء بعد المراجعة | تجميع التسليمات وتجربتها مع بعض قبل نقل النسخة المستقرة إلى `main`. |

كل فرع يرفع ملفاته بس، ويفتح `Pull Request` على `dev`. أي تغيير في عقد مشترك يتراجع مع الأجزاء اللي بتستخدمه.
ملفات `build/` و`.cache/` وإعدادات المحرر بتفضل محلية، و`docs/PROTOCOL.md` مسؤولية مشتركة لفريق الشبكة.

### رحلة الرسالة من الكتابة لحد الشاشة — `Message Lifecycle`

```mermaid
flowchart LR
    TYPE["ImGui: type + Send"] --> SEND["sendMessage()"]
    SEND --> IPC["TCP / Shared Memory"]
    IPC --> READER["Receiver Thread"]
    READER --> CALLBACK["onMessageReceived()"]
    CALLBACK --> QUEUE["Copy to UI Queue"]
    QUEUE --> FRAME["ImGui Frame: update screen"]
```

الشاشة بتضيف الرسالة لما حدث الاستقبال يوصل، مش لحظة الضغط على `Send`.
كده نفس المسار يعرض رسائلنا ورسائل باقي المستخدمين من غير نسختين لنفس الرسالة.

## 3. النظام الأول: `System B — Shared Memory`

فريق الجزء ده عبد الرحمن وأحمد. الحد بين الطبقتين هو `shm/shm_core.h`؛ كل طبقة تقدر تتطور وتتجرب من غير معرفة تفاصيل التانية.

### الطبقة الأولى: `Sync Core`

التنفيذ الحقيقي المخطط له في `shm/shm_core_win.cpp`. هو المسؤول عن الذاكرة والتزامن وسجل المستخدمين وصناديقهم.
التنفيذ الحالي البديل موجود في `shm/mock_core.cpp`، ومش بيستخدم موارد `Win32` فعلية.

كل مستخدم ليه `Per-User Mailbox`: صندوق دائري بسعة `MAILBOX_SIZE = 64`، والقراءة منه بترتيب `FIFO`.
الرسالة بتتنسخ لصندوق كل مستلم؛ طابور مشترك واحد هيخلي أول قارئ يسحبها قبل الباقيين.

| النوع | دوره |
|---|---|
| `SharedChatBlock` | يضم `magic` و`version` وسجل `users` وصناديق `mailboxes`. |
| `UserSlot` | يحفظ `active` و`pid` و`username` لكل مكان. |
| `UserMailbox` | يحفظ `head` للكتابة و`tail` للقراءة ومصفوفة `buffer`؛ المؤشرات بتلف مع نهاية الصندوق. |

الأنواع دي `POD`: حقول بسيطة ومصفوفات ثابتة بنفس الشكل عند كل العمليات.
مفيش جواها `std::string` أو `std::vector` أو مؤشرات لذاكرة خاصة بعملية أو مقابض `HANDLE` محلية.

| أداة `Win32` | استخدامها |
|---|---|
| `CreateFileMappingA` | إنشاء أو فتح `Local\oschat_shm` بحجم `sizeof(SharedChatBlock)`. |
| `MapViewOfFile` | إتاحة البلوك المشترك جوه مساحة عناوين العملية. |
| `CreateMutexA` | حماية التهيئة والسجل وتحديثات كل صندوق. |
| `CreateSemaphoreA` | عد الأماكن الفاضية والرسائل الجاهزة لكل صندوق. |

`Local\oschat_init_mutex` يحمي التهيئة مرة واحدة، و`Local\oschat_reg_mutex` يحمي السجل.
لكل مكان، `Local\oschat_empty_<i>` يبدأ بـ64، و`Local\oschat_full_<i>` يبدأ بصفر، و`Local\oschat_mbox_<i>` يحمي النسخ والمؤشرات.

نفتح الذاكرة الموجودة من غير تصفيرها، ونتحقق من `magic` و`version` قبل الاستخدام.
تفاصيل إنشاء الموارد وترتيب الأقفال والتعامل مع `WAIT_ABANDONED` موجودة في `docs/SHM_DESIGN.md`.

| الدالة في `shm/shm_core.h` | مسؤوليتها |
|---|---|
| `core_init()` | تفتح أو تنشئ الموارد وتتحقق من التهيئة؛ ترجع نجاح العملية. |
| `core_close()` | تحرر موارد العملية عند الإغلاق بعد توقف الخيوط. |
| `core_registry_add()` | تتحقق من الاسم وتكراره، وتحجز مكان وتجهز صندوقه؛ ترجع رقم المكان أو `-1`. |
| `core_registry_remove()` | تلغي التسجيل وتعيد الصندوق والعدادات للوضع الفاضي. |
| `core_registry_list()` | تنسخ قائمة الأسماء النشطة وأرقام أماكنها وترجع عددهم. |
| `core_registry_get_slot()` | تنسخ بيانات مكان نشط، ومنها `PID`؛ ترجع `false` عند الفشل. |
| `core_mailbox_push()` | تضع رسالة في صندوق مستلم؛ ترجع `false` لو المكان غير صالح أو انتهت المهلة أو حصل فشل. |
| `core_mailbox_pop()` | تسحب الرسالة الجاية؛ ترجع `ShmPopResult::Success` أو `Timeout` أو `Error`. |

### الطبقة التانية: `Session Layer` و`SharedMemBackend`

الطبقة دي بتستخدم دوال العقد فقط؛ مابتلمسش مؤشرات `Win32` أو عدادات الصندوق أو الأقفال مباشرة.
الأسماء الجاية هي العمليات المخطط لها في `shm_session`، ولسه مش دوال متنفذة في المستودع:

- `chat_join`: يجهز النواة، ويسجل الاسم و`PID`، ويبدأ استقبال رسائل المستخدم.
- `chat_broadcast`: يبني `ChatMessage`، وياخد قائمة المستلمين، ويبعت نسخة لكل صندوق مطلوب، بما فيهم المرسل حسب الاتفاق الموحد.
- `reader_loop`: يسحب من صندوق المستخدم وينادي `onMessageReceived`؛ مهلة `SHM_POP_TIMEOUT_MS = 250` تسمح بمراجعة طلب التوقف.
- `chat_leave`: يطلب توقف خيط الاستقبال ويستنى نهايته، وبعدها يلغي التسجيل وينهي الموارد اللي تخص الجلسة.
- `SharedMemBackend`: يحوّل نداءات `ChatBackend` للعمليات دي، ويوصل أحداث الرسائل والمستخدمين والأخطاء والخروج.

**سياسة الامتلاء — `Full-buffer Policy`:** الانتظار الافتراضي `SHM_PUSH_TIMEOUT_MS = 100` مللي ثانية لكل مستلم.
لو مفيش مكان، نتخطى الرسالة الجديدة للمستلم ده ونكمل للباقي، من غير قفل السجل أثناء الانتظار أو إعادة محاولة بلا نهاية.

التوزيع بالتتابع ممكن يستنى 100 مللي ثانية عند كل صندوق مليان؛ دي مش مهلة واحدة لكل عملية `Broadcast`.

**استعادة الأماكن — `Crash Recovery`:** نقرأ `PID` من العقد، ونستخدم `OpenProcess` مع `SYNCHRONIZE`.
لو `WaitForSingleObject` بمهلة صفر رجع `WAIT_OBJECT_0`، العملية انتهت؛ بعدها نقفل المقبض باستخدام `CloseHandle`.

فشل `OpenProcess` لوحده مش دليل موت العملية. كمان `PID` ورقم المكان ممكن يتعاد استخدامهم.
قبل حذف التسجيل لازم تنسيق يمنع حذف مستخدم جديد؛ العقد الحالي مفيهوش مقارنة وحذف ذريين لهوية التسجيل.

### الدمج بالمحاكاة وبعدين الاستبدال

`shm/CMakeLists.txt` بيبني حاليًا `shm_mock_core` من `mock_core.cpp` ويربطه بـ`common_headers` و`Threads::Threads`.
نطوّر `Session Layer` قدّام نفس العقد؛ المحاكاة تسمح بمستخدمين كخيوط جوه عملية واحدة بس، مش نوافذ مستقلة.

وقت تجهيز النسخة الحقيقية، نختار `shm_core_win.cpp` بدل `mock_core.cpp` في هدف النواة ونحدّث رابط الطبقة اللي فوقه.
نربط تنفيذ واحد بس، لأن الملفين هيعرّفوا نفس الدوال الثمانية؛ كود `Session Layer` نفسه مايتغيّرش.

في المحاكاة، خروج مستخدم يستخدم `core_registry_remove()` فقط؛ `core_close()` بتصفر حالة كل المستخدمين.
نقفل النواة مرة واحدة عند انتهاء المحاكاة كلها، ونجرب مشاركة العمليات الفعلية بعد جاهزية تنفيذ `Win32`.

## 4. النظام التاني: `System A — Sockets`

فريق الجزء ده آلاء وبسملة. التنفيذ لسه مخطط له؛ الحد بين الطبقتين هو اتفاق الشبكة في `docs/PROTOCOL.md`.

### الطبقة الأولى: `TCP Server`

الملف المخطط له هو `socket/server.cpp`، وبيطلع برنامج مستقل عن الواجهة.
أهداف `Server` و`SocketBackend` في `CMake` لازم تربط مكتبة `ws2_32` لاستخدام `Winsock2`.
دورة التشغيل باستخدام `Winsock2` بتبقى كده:

```text
WSAStartup -> socket -> bind -> listen -> accept
                                      |
                                      +-> std::thread per client -> recv loop
Shutdown: close sockets -> join threads -> WSACleanup
```

- كل عميل ليه `std::thread` للاستقبال، وقائمة العملاء محمية بـ`std::mutex`، مع التحقق من الاسم وحد `MAX_USERS` قبل قبول الانضمام.
- `Server` يستقبل `MSG` ويوزعها، ويرسل `USERLIST` محدثة بعد دخول أو خروج مستخدم.
- ناخد نسخة آمنة من المستلمين من غير مسك قفل القائمة أثناء إرسال قد يطول؛ عمر الاتصال لازم يفضل صالح طول الإرسال.
- نمنع تداخل رسالتين على نفس الاتصال بقفل إرسال لكل عميل أو طابور إرسال، ونتعامل مع الإرسال الجزئي من `send()`.
- عند انقطاع عميل، نشيله بأمان ونحدّث القائمة ونقفل موارده؛ الإغلاق الكامل يصحّي خيوط الاستقبال قبل انتظار نهايتها.

### الطبقة التانية: `TCP Client & SocketBackend`

الملفان المخطط لهما `socket/SocketBackend.h` و`socket/SocketBackend.cpp`.
الكلاس `SocketBackend` يرث `ChatBackend`، ويستخدم `connect()` بعنوان ومنفذ شاشة الدخول، ثم يبدأ خيط `recv()` خلفي.

| الرسالة المخطط لها | معناها |
|---|---|
| `JOIN` | طلب دخول بالاسم، مع رد يوضح القبول أو الرفض. |
| `MSG` | رسالة دردشة وبيانات المرسل والوقت حسب الاتفاق. |
| `LEAVE` | طلب خروج منظم. |
| `USERLIST` | قائمة المستخدمين الحالية. |

`docs/PROTOCOL.md` لسه فيه `TODO`؛ أسماء الرسائل موجودة كعناوين، لكن شكلها وحدودها مش متحددين.
قبل ربط الطرفين، الفريق يثبت فيه `Framing Protocol`، وترميز `UTF-8`، وحدود الأحجام، ووحدة الوقت، ورد الدخول، وطريقة عرض الأخطاء.

`TCP` تدفق بايتات: استدعاء `recv()` ممكن يرجع جزء رسالة أو كذا رسالة مع بعض.
اقتراح واضح للاتفاق هو `Length Prefix` ثابت بترتيب `Network Byte Order`، وبعده محتوى بالصيغة المتفق عليها؛ ده اقتراح لسه محتاج اعتماد في `docs/PROTOCOL.md`.

العميل يحتفظ بالبايتات لحد اكتمال الرسالة، ويتحقق من طولها قبل تخصيص الذاكرة أو قراءتها.
رجوع `recv()` بصفر معناه الطرف التاني قفل الاتصال؛ `SOCKET_ERROR` محتاج فحص `WSAGetLastError()`، وإنهاء الجلسة لو الخطأ نهائي.

الخروج الطبيعي يرسل `LEAVE` لو أمكن، ويستخدم `shutdown()` و`closesocket()` لفك انتظار الاستقبال، ثم ينتظر الخيط قبل تحرير الكائن.
حدث `onDisconnected` يتبعت مرة واحدة، سواء الخروج بطلب المستخدم أو بسبب انقطاع الاتصال.

### طريقة التشغيل مع الواجهة

`Server` يشتغل كبرنامج أوامر مستقل أو في الخلفية؛ مش جزء من دورة رسم `ImGui`.
لو على نفس الجهاز، الواجهة تستخدم `127.0.0.1`؛ لو على جهاز تاني، تستخدم عنوانه في `LAN` ونفس المنفذ المتفق عليه مع السماح بالاتصال في `Firewall`.

## 5. واجهة المستخدم: `GUI` باستخدام `Dear ImGui` — رضوى

### ملفات الربط

- نضمّن `common/ChatBackend.h` و`common/common.h`، ونحتفظ بالكائن من خلال `std::unique_ptr<ChatBackend>`.
- مكتبة `gui/third_party/imgui/`: نبني `imgui.cpp` و`imgui_draw.cpp` و`imgui_tables.cpp` و`imgui_widgets.cpp`.
- من `gui/third_party/imgui/backends/`: نبني `imgui_impl_win32.cpp` و`imgui_impl_dx11.cpp`، ونضمّن ملفاتهم مع `imgui.h`.
- برنامج الواجهة مسؤول كمان عن نافذة `Win32` وتهيئة `DirectX 11` ودورة الرسم؛ يربط `d3d11` و`dxgi` و`d3dcompiler` و`dwmapi` و`user32` و`gdi32`.

### بديل جاهز لتجربة الواجهة — `MockBackend`

ده نموذج محلي مستقل عن `shm/mock_core.cpp`؛ بيجرب الدخول والأحداث وعرض رسالة مرتدة، ومش بيعمل تواصل بين مستخدمين.
انسخه في ملف تجريبي للواجهة، واضف `common/` لمسار التضمين؛ سجّل الأحداث قبل الدخول لأنها ممكن تتنادى فورًا.

```cpp
#include "ChatBackend.h"
#include <algorithm>
#include <chrono>
class MockBackend final : public ChatBackend {
    std::string name_;
    void error() { if (onError) onError("Invalid state or input"); }
public:
    bool connectToChat(const std::string& username,
                       const std::string& = DEFAULT_HOST, uint16_t = DEFAULT_PORT) override {
        if (!name_.empty() || username.empty() || username.size() >= MAX_USERNAME ||
            username.find('\0') != std::string::npos) { error(); return false; }
        name_ = username;
        if (onUsersUpdated) onUsersUpdated({name_});
        return true;
    }
    void sendMessage(const std::string& text) override {
        if (name_.empty() || text.empty() || text.size() >= MAX_MSG_LEN ||
            text.find('\0') != std::string::npos) { error(); return; }
        ChatMessage msg{};
        std::copy(name_.begin(), name_.end(), msg.sender);
        std::copy(text.begin(), text.end(), msg.text);
        msg.timestamp = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        if (onMessageReceived) onMessageReceived(msg);
    }
    void disconnect() override {
        if (name_.empty()) return;
        name_.clear();
        if (onUsersUpdated) onUsersUpdated({});
        if (onDisconnected) onDisconnected();
    }
};
```

النموذج بيتنادى من خيط الواجهة فقط، وبيرفض النص الطويل بدل قطعه.
قيمة `timestamp` فيه بالثواني من `Unix Epoch` للتجربة؛ نثبت الاتفاق قبل ربط التنفيذين الحقيقيين. نص خطأ النموذج يتترجم لرسالة مناسبة في الواجهة.

### الشاشة الأولى: اختيار النظام — `Mode Selection`

```text
+------------------------------------------------------+
|                    OS Chat Systems                   |
|                                                      |
|             [ System A: Network Sockets ]            |
|             [ System B: Shared Memory   ]            |
|                                                      |
+------------------------------------------------------+
```

الاختيار بيحفظ الوضع، ويجهز نوع `Backend` المطلوب، ويفتح شاشة الدخول. وقت التطوير نستخدم `MockBackend` مكان التنفيذ الحقيقي.

### الشاشة التانية: الدخول — `Join Screen`

```text
+------------------------------------------------------+
| Join Chat                         Mode: Sockets      |
|                                                      |
| Username  [ Ahmed                                  ] |
| Server IP [ 127.0.0.1                              ] |
| Port      [ 5050                                   ] |
|                                                      |
| [ Back ]                             [ Join Chat ]   |
| Status: Ready                                        |
+------------------------------------------------------+
```

حقلا `Server IP` و`Port` يظهروا في وضع `Sockets` فقط؛ وضع `Shared Memory` محتاج الاسم بس.

### الشاشة التالتة: غرفة الدردشة — `Chat Room`

```text
+-------------------+--------------------------------------------+
| Online Users      | Chat Room                                  |
| Mode: Sockets     +--------------------------------------------+
|                   | [10:30] Ahmed: Hello                       |
| * Ahmed           | [10:31] Radwa: Hi                          |
| * Radwa           |                                            |
|                   | Message feed (scrollable)                  |
|                   |                                            |
+-------------------+--------------------------------------------+
| Message [                               ] [ Send ] [ Leave ]   |
+----------------------------------------------------------------+
```

الوضع النشط ظاهر جنب قائمة المتصلين، والرسايل بتتعرض بصيغة `[HH:MM] Sender: Text`.
القائمة قابلة للتمرير، وتنسيق الوقت بيتعمل في الواجهة بعد تحويل الوحدة المتفق عليها.

### الأزرار ودورة العرض

1. عند `Join`: نتحقق من الاسم والمدخلات، ونسجل الأحداث الأربعة، وبعدها ننادي `connectToChat()`؛ ندخل الغرفة لو نجح، ونعرض السبب لو فشل.
2. عند `Send`: نتحقق من طول النص، وننادي `sendMessage()` ونفضي حقل الكتابة؛ العرض يحصل من `onMessageReceived` بس.
3. عند `Leave`: نعطّل الإرسال، وننادي `disconnect()`، ونضمن توقف خيط الاستقبال قبل تدمير `Backend`، ونرجع لشاشة الدخول.

لو الاتصال ممكن يطول، ننفّذ محاولة الدخول بعيد عن دورة الرسم، مع منع محاولتين على نفس الكائن في نفس الوقت.
حدث `onDisconnected` ممكن يحصل أثناء `disconnect()`؛ نحدّث حالة الشاشة ونؤجل تدمير الكائن لحد ما الاستدعاء والخيط يخلصوا.

**أمان الخيوط:** أحداث التنفيذ الحقيقي تحط نسخ البيانات في طابور محمي بـ`std::mutex`؛ ماتناديش `ImGui` ولا تعدّل قوائم الرسم من خيط الاستقبال.
في بداية كل `Frame`، خيط الواجهة ينقل الأحداث لقائمة محلية تحت القفل، ويسيبه، وبعدها يحدّث الحالة ويرسم.

عند إغلاق النافذة، نوقف `Backend` وننتظر خيوطه قبل تحرير طابور الأحداث أو البيانات اللي الأحداث بتستخدمها.
نجرب قبل الدمج: دخول مرفوض، رسالة ظاهرة مرة واحدة، تحديث المستخدمين، خروج منظم، وانقطاع مفاجئ؛ ونضيف امتلاء الصندوق لتجربة `Shared Memory`.
