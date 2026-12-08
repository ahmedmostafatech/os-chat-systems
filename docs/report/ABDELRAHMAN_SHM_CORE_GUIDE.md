# دليل مبسط لنواة `Shared Memory` بتاعة عبدالرحمن

## الصورة الكبيرة

النواة في `shm/shm_core_win.cpp` هي طبقة `Win32` منخفضة المستوى. هي لا تعرف واجهة المستخدم ولا `SharedMemBackend`؛ مهمتها توفير ذاكرة مشتركة وسجل مستخدمين وصندوق رسائل آمن لكل مستخدم. الجلسة الموجودة في `shm/shm_session.cpp` تستدعي الدوال المعلنة في `shm/shm_core.h`، وبكده يفضل شكل التطبيق واحد سواء استخدمنا `mock_core.cpp` أو النواة الحقيقية.

## شكل البيانات داخل الذاكرة

`SharedChatBlock` يحتوي على `magic` و`version`، وبعدهم مصفوفة `users` من نوع `UserSlot` ومصفوفة `mailboxes` من نوع `UserMailbox`. كل `UserSlot` فيها `active` و`pid` و`username`. كل `UserMailbox` فيها `head` و`tail` ومصفوفة `ChatMessage` بحجم `MAILBOX_SIZE`. البيانات `POD`، لذلك لا توجد مؤشرات أو كائنات `C++` غير صالحة بعد نقلها بين العمليات.

الثوابت الأساسية موجودة في `common/common.h`: عدد الخانات `MAX_USERS = 8`، طول الاسم `MAX_USERNAME = 32`، طول النص `MAX_MSG_LEN = 256`، وحجم الصندوق `MAILBOX_SIZE = 64`.

## تهيئة الموارد في `core_init`

1. تنشئ العملية `SHM_INIT_MUTEX` باستخدام `CreateMutexA`.
2. تمسك القفل، ثم تستدعي `CreateFileMappingA` على `INVALID_HANDLE_VALUE` بحجم `sizeof(SharedChatBlock)` واسم `SHM_OBJ_NAME`.
3. تستدعي `MapViewOfFile` للحصول على عنوان الذاكرة في العملية الحالية.
4. لو الكائن جديد، تصفر الذاكرة وتكتب `SHM_MAGIC` و`SHM_VERSION`. لو موجود، تتحقق من القيمتين وترفض ذاكرة بإصدار غير معروف.
5. تنشئ `SHM_REGISTRY_MUTEX`، ثم تنشئ لكل خانة `gSlotMutex` و`gEmptySem` و`gFullSem` بأسماء مبنية من رقم الخانة.
6. تطلق قفل التهيئة بعد اكتمال كل الموارد.

استخدام أسماء `Local\\` يخلي الموارد متاحة للعمليات في نفس جلسة `Windows`. فتح نفس الاسم يعيد مقبضا لنفس كائن النظام بدلا من إنشاء حالة محلية جديدة.

## لماذا توجد ثلاثة أدوات تزامن لكل صندوق

- `gSlotMutex[slot]` يحمي قراءة وكتابة `head` و`tail` والرسالة نفسها.
- `gEmptySem[slot]` يعد الأماكن الفارغة. يبدأ عند `MAILBOX_SIZE`، وينقص مع `core_mailbox_push`.
- `gFullSem[slot]` يعد الرسائل الجاهزة. يبدأ عند صفر، ويزيد بعد الكتابة، وينقص قبل `core_mailbox_pop`.

الكاتب ينتظر `gEmptySem`، ثم يمسك `gSlotMutex` ويكتب الرسالة ويحرك `head`، وبعدها يزيد `gFullSem`. القارئ ينتظر `gFullSem`، ثم يمسك نفس القفل ويقرأ الرسالة ويحرك `tail`، وبعدها يزيد `gEmptySem`. ترتيب الخطوات يمنع القراءة قبل اكتمال الكتابة ويمنع الكتابة فوق رسالة لم تُقرأ.

## شرح ملفات ودوال النواة

### `shm/shm_core.h`

الملف يعلن `UserSlot` و`UserMailbox` و`SharedChatBlock` و`ShmPopResult`، بالإضافة إلى العقد العام: `core_init` و`core_close` و`core_registry_add` و`core_registry_remove` و`core_registry_list` و`core_registry_get_slot` و`core_mailbox_push` و`core_mailbox_pop`.

### `shm/shm_core_win.cpp`

- `slotName` يركب اسم كائن `Win32` من بادئة ورقم الخانة.
- `nameLen` يحسب طول الاسم داخل حد `MAX_USERNAME` حتى لا يقرأ خارج المصفوفة.
- `resetMailboxState` يصفر مؤشرات الصندوق، يمسح الرسائل، ويفرغ عداد `gFullSem` مع إعادة التذاكر إلى `gEmptySem`.
- `core_registry_add` يمسك `gRegistryMutex`، يمنع الاسم المكرر، يختار أول خانة فاضية، يسجل `pid` والاسم، ثم يعيد الصندوق لحالة البداية.
- `core_registry_remove` يمسح `active` و`pid` والاسم بعد أخذ قفل السجل وقفل الصندوق.
- `core_registry_list` ينسخ أسماء المستخدمين والخانات النشطة تحت قفل السجل.
- `core_registry_get_slot` يرجع نسخة آمنة من `UserSlot`.
- `core_mailbox_push` ينتظر مكانا فارغا بمهلة `timeout_ms`، ثم يكتب `ChatMessage` ويعلن رسالة جاهزة.
- `core_mailbox_pop` ينتظر رسالة بمهلة، ويرجع `ShmPopResult::Timeout` عند انتهاء المهلة أو `ShmPopResult::Error` عند حالة غير صالحة.
- `core_close` يفك `MapViewOfFile` ويغلق كل المقابض المحلية عبر `CloseHandle`.

### `shm/shm_session.cpp`

`chat_join` يهيئ النواة، ينظف خانات العمليات المنتهية، ويسجل الاسم مع `GetCurrentProcessId`. `chat_broadcast` يبني `ChatMessage` ويرسله إلى نسخة من قائمة الخانات. `chat_receive_next` يقرأ صندوق الجلسة الحالية. `chat_leave` يرسل إشعار الخروج ثم يستدعي `core_registry_remove`.

في `chat_reap_dead_users`، تفتح الجلسة مقبض مراقبة باستخدام `OpenProcess(SYNCHRONIZE, FALSE, pid)`، ثم تستخدم `WaitForSingleObject(process, 0)`. القيمة `WAIT_OBJECT_0` تعني إن العملية انتهت، وساعتها تتحرر الخانة. العملية الحالية لا تفحص نفسها.

### `shm/SharedMemBackend.cpp`

`SharedMemBackend::connectToChat` يستدعي `chat_join` ويبدأ `reader_thread_`. حلقة `readerLoop` تنتظر `SHM_POP_TIMEOUT_MS`، تنادي `onMessageReceived` عند وصول رسالة، وتحدّث `onUsersUpdated` عندما تتغير القائمة. `disconnect` يوقف الخيط، ينتظر انتهائه، ثم ينادي `chat_leave`.

## رحلة الرسالة

```mermaid
flowchart LR
    A[Process 1 Ahmed] --> B[core_mailbox_push]
    B --> C[Win32 Shared Memory]
    C --> D[Named Mutex and Semaphores]
    D --> E[core_mailbox_pop]
    E --> F[Process 2 Abdelrahman]
```

الرسالة لا تنتقل عن طريق `socket` ولا عن طريق نسخة وسيطة في `GUI`: العملية الأولى تكتب `ChatMessage` في صندوق العملية الثانية، ثم ترفع `gFullSem`. خيط العملية الثانية يصحى، يقرأ الرسالة، ويرجع مكانا فارغا إلى `gEmptySem`.

## منع `Race Condition` و`Deadlock`

قفل السجل يؤخذ قبل اختيار الخانة أو حذفها. وعند الإضافة أو الحذف يؤخذ قفل الخانة بعد قفل السجل، ثم يحرر قفل الخانة قبل قفل السجل. عمليات الصندوق تأخذ قفل الخانة فقط، فمفيش مسار واضح بيرجع يمسك قفل السجل وهو ماسك قفل الصندوق.

المهلات في `core_mailbox_push` و`core_mailbox_pop` بتحد الانتظار على `Semaphore`، لكنها مش ضمان كامل ضد `Deadlock`؛ نتائج `WaitForSingleObject` الخاصة بالأقفال نفسها مش كلها متحققة. وفيه نقطتين محتاجين مراجعة قبل الاعتماد الإنتاجي: `resetMailboxState` بتفرغ تذاكر `full` وترجع مقابلها إلى `empty`، لكنها ما بتعيدش `empty` صراحة للسعة الكاملة لو حصل تداخل مع عملية معلقة؛ وكمان مفيش رقم جيل لكل تسجيل، فعملية متأخرة ممكن تشوف الخانة بعد ما اتسجل فيها مستخدم جديد. بنفس الشكل، `chat_reap_dead_users` بتقرأ بيانات المستخدم ثم تحذف برقم الخانة فقط، وده يفتح سباق لو الخانة اتبدلت بين القراءتين. الأفضل إضافة تعريف تسجيل/جيل والتحقق منه وقت الحذف والإرسال، وفحص نتائج الانتظار.

## قاموس سريع لأسئلة المناقشة

| السؤال | إجابة نموذجية |
|---|---|
| لماذا `CreateFileMappingA` بدل ذاكرة عادية؟ | لأنها تنشئ منطقة باسم مشترك يمكن لعمليتين مستقلتين فتحها وربطها في عناوين مختلفة. |
| لماذا نحتاج `MapViewOfFile`؟ | لأن مقبض الـ`File Mapping` وحده لا يعطي مؤشرا للبيانات؛ `MapViewOfFile` يربط المنطقة بعنوان صالح للعملية. |
| ماذا يضمن `SHM_INIT_MUTEX`؟ | يمنع عمليتين من تصفير `SharedChatBlock` في نفس الوقت أثناء أول تهيئة. |
| لماذا لكل مستخدم صندوق؟ | عشان الرسالة الموجهة لمستخدم بطيء لا توقف قارئي باقي المستخدمين. |
| ماذا يحدث إذا امتلأ الصندوق؟ | `core_mailbox_push` ينتظر إلى `SHM_PUSH_TIMEOUT_MS` ثم يرجع `false`، وتكمل الجلسة الإرسال لباقي الخانات. |
| كيف نكتشف عملية ماتت؟ | نخزن `pid`، ونفحصه بمقبض `SYNCHRONIZE` و`WaitForSingleObject`، ثم ننظف الخانة. |
| هل `core_close` يمسح الذاكرة المشتركة؟ | لا يمسحها ككائن عالمي؛ هو يفك العرض ويغلق مقابض العملية. الكائن يختفي بعد إغلاق آخر مقبض. |
| كيف نتجنب `Deadlock`؟ | نلتزم بترتيب الأقفال، ونحرر قفل الخانة قبل قفل السجل، ولا ننتظر `Semaphore` أثناء قفل السجل. |

## ملاحظات مراجعة قبل الدمج

التوقيعات الحالية متطابقة بين `shm_core_win.cpp` و`shm_core.h`، لكن البناء لازم يربط ملف النواة الحقيقية بدلا من `mock_core.cpp` عند تشغيل `Windows`. بعد ذلك يجب تسجيل مخرجات اختبار `--auto-test` وتجربة عمليتين مستقلتين فعليا قبل فتح `Pull Request` إلى `dev`.
