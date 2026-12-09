# تقرير جاهزية دمج `Shared Memory`

## الحالة السريعة

طبقة النواة الحقيقية مكتوبة في `shm/shm_core_win.cpp` ومتوافقة مع العقد المعلن في `shm/shm_core.h`. الطبقة بتفتح أو تنشئ كائن `Local\\oschat_shm`، وبتحط سجل المستخدمين وصناديق الرسائل في `SharedChatBlock` داخل ذاكرة مشتركة. التنسيق بين العمليات حاصل عن طريق كائنات `Win32` المسماة، والطبقة العلوية في `shm/shm_session.cpp` بتستخدم واجهة النواة فقط.

الدمج المطلوب في `shm/CMakeLists.txt` هو إبقاء `shm_mock_core` كهدف مرجعي للاختبارات المحلية، وإنشاء هدف حقيقي اسمه `shm_core` يضم `shm/shm_core_win.cpp` مع `shm/shm_session.cpp` و`shm/SharedMemBackend.cpp`، ثم ربط `chat_shm_cli` بالهدف الحقيقي على `Windows`. كده التشغيل الفعلي مايعتمدش على `mock_core.cpp`.

## اللي خلصه عبدالرحمن

| الجزء | النتيجة |
|---|---|
| الذاكرة المشتركة | `CreateFileMappingA` مع `MapViewOfFile` على `Local\\oschat_shm`. |
| تهيئة الذاكرة | `SHM_INIT_MUTEX` بيضمن إن عملية واحدة بس تكتب `magic` و`version` أول مرة. |
| سجل المستخدمين | `core_registry_add` و`core_registry_remove` و`core_registry_list` و`core_registry_get_slot`. |
| صناديق الرسائل | لكل خانة `UserMailbox` دائري بحجم `MAILBOX_SIZE`، ومعاه مؤقتا `empty` و`full`. |
| الحماية | `SHM_REGISTRY_MUTEX` يحمي السجل، و`MUTEX_MBOX_PREFIX` يحمي كل صندوق. |
| تنظيف العمليات | `shm/shm_session.cpp` بيستخدم `OpenProcess` و`WaitForSingleObject` لاكتشاف العملية المنتهية. |

## فرق التشغيل بين المحاكاة والنواة الحقيقية

| نقطة المقارنة | `mock_core.cpp` | النواة الحقيقية في `shm_core_win.cpp` |
|---|---|---|
| نطاق البيانات | حالة داخل نفس العملية | `SharedChatBlock` مشتركة بين عمليات `Windows` |
| إنشاء الموارد | هياكل و`mutex` محلية | `CreateFileMappingA` و`CreateMutexA` و`CreateSemaphoreA` |
| استقبال رسالة | مناسب لاختبار الخيط داخل برنامج واحد | `MapViewOfFile` ثم قراءة صندوق العملية الأخرى |
| هوية العملية | غير مطلوبة فعليا | `GetCurrentProcessId` محفوظ في `UserSlot.pid` |
| التعافي من الانهيار | لا يمثل عملية خارجية | `OpenProcess(SYNCHRONIZE, ...)` ثم إزالة الخانة المنتهية |
| تنظيف الصندوق | إعادة مؤشرات `head` و`tail` وتفريغ العدادات | نفس الإعادة تحت قفل الخانة، مع تفريغ `full` وإرجاع التذاكر إلى `empty` |

## فحص التوافق بين الطبقتين

أسماء وتواقيع الدوال التي تستدعيها الجلسة موجودة بنفس الأنواع في `shm/shm_core.h`: `core_init`، `core_registry_add`، `core_registry_remove`، `core_registry_list`، `core_registry_get_slot`، `core_mailbox_push`، `core_mailbox_pop`، و`core_close`. قيمة `ShmPopResult` فيها `Success` و`Timeout` و`Error`، وهي نفس القيم التي يفحصها `SharedMemBackend`.

الطبقة بتعمل `core_registry_list` كنسخة من السجل قبل الإرسال؛ لذلك الرسالة لا تمسك قفل السجل أثناء كل عمليات الدفع. كل دفع ينتظر `SHM_PUSH_TIMEOUT_MS` فقط، فلو صندوق مستخدم بطيء أو ممتلئ، باقي المستخدمين يفضلوا يستقبلوا الرسالة. عند الخروج، `chat_leave` يبعت إشعارا ثم ينظف الخانة من خلال `core_registry_remove`.

## نتيجة البناء والفحص

- [x] حل تعارض `shm/CMakeLists.txt` مع الاحتفاظ بـ`shm_session.cpp` و`SharedMemBackend.cpp` و`cli_shm_test.cpp`.
- [x] ربط هدف `shm_core` الحقيقي بـ`shm_core_win.cpp` وطبقة الجلسة والمحوّل على `Windows`.
- [x] إبقاء `shm_mock_core` هدفا مستقلا، من غير ربطه بتشغيل `Windows` الحقيقي.
- [x] البناء باستخدام `MinGW` و`Ninja` مع `-Wall -Wextra -Wpedantic -Werror`؛ اكتمل بناء `chat_shm_cli.exe` من غير أخطاء أو تحذيرات.
- [ ] فحص `clangd`: الأداة غير متاحة في بيئة التنفيذ، لذلك لا أقدر أسجل نتيجة تشخيصات.

## نتائج اختبار `Multi-Process IPC`

شغّلت عمليتين منفصلتين من `chat_shm_cli.exe` بالتزامن. دخلت الأولى باسم `Ahmed` والثانية باسم `Abdelrahman`، ثم كتبت الأولى `Hello from Ahmed`. ظهر النص عند العملية الثانية من خلال `onMessageReceived`، وظهرت قائمة الاسمين في العمليتين. خرجتا برمز `0`، وبعدهما دخل `Observer` وظهرت قائمته وحده؛ ده يؤكد إن الخانتين السابقتين اتنضفوا.

مخرجات العمليتين بعد تشغيلهما بالتزامن:

```text
--- AHMED STDOUT ---

Users: Ahmed
> Commands: /users, /quit. Type a message to send.
>
[01:10] System: Ahmed joined the chat
>
[01:10] System: Abdelrahman joined the chat
>
Users: Ahmed Abdelrahman
> >
[01:10] Ahmed: Hello from Ahmed
> Users: Ahmed Abdelrahman
>
Disconnected.
--- AHMED STDERR ---
--- ABDELRAHMAN STDOUT ---

Users: Ahmed Abdelrahman
> Commands: /users, /quit. Type a message to send.
>
[01:10] System: Abdelrahman joined the chat
>
[01:10] Ahmed: Hello from Ahmed
> Users: Ahmed Abdelrahman
>
Disconnected.
--- ABDELRAHMAN STDERR ---
EXIT_CODES Ahmed=0 Abdelrahman=0
```

فحص الخانات بعد الخروج:

```text
Users: Observer
> Commands: /users, /quit. Type a message to send.
>
[01:10] System: Observer joined the chat
> Users: Observer
>
Disconnected.
EXIT_CODE Observer=0
```

واختبار `--auto-test` اكتمل بالنص التالي:

```text
PASS: Ahmed, Abdelrahman, and Radwa connected, received user lists and messages, and disconnected cleanly.
```

الاختبار الآلي الحالي بيجرب الأسماء بالتتابع داخل عملية واحدة؛ اختبار العمليتين أعلاه هو دليل `IPC` الحقيقي بين عمليتين منفصلتين.

## خطوات التسليم إلى `dev`

1. راجع `git status` وتأكد إن الملفات المصدرية والتقارير الأربعة فقط هي المقصودة.
2. افتح `Pull Request` من `feature/shm-integration` إلى `dev`، واذكر إن النواة الحقيقية متوصلة بالفعل بطبقة الجلسة.
3. بعد الموافقة، اربط `SharedMemBackend` بالـ`GUI` في سطر واحد داخل نقطة إنشاء الـbackend، مع الحفاظ على `ChatBackend` كواجهة مشتركة.

## ملاحظات مراجعة

- `chat_leave` بينادي `core_close` بعد إزالة المستخدم، فمقابض العملية بتتقفل صراحة. كائنات `Windows` المسماة بتفضل متاحة للعمليات الأخرى وبتختفي بعد إغلاق آخر مقبض.
- `core_registry_add` يمنع الاسم المكرر، ويرفض الاسم الفارغ أو الأطول من `MAX_USERNAME - 1`.
- `core_mailbox_pop` يرجع `Timeout` بدلا من حبس خيط القراءة إلى الأبد.
