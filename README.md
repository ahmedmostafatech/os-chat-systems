# مشروع الدردشة `OS Chat Systems`

ده مشروع مادة نظم التشغيل. بنعمل نفس فكرة الدردشة بطريقتين من طرق التواصل بين العمليات، أو `IPC`، عشان نقارن نقل الرسائل والتزامن وطريقة التعامل مع المستخدمين.

المشروع بيستخدم `C++17` على `Windows`. واجهة المستخدم المخطط لها بتستخدم `Dear ImGui` مع `Win32` و`DirectX 11`، وملفات المكتبة موجودة في `gui/third_party/imgui/`.

## فكرة المشروع

| المقارنة | `System A (Sockets)` | `System B (Shared Memory)` |
|---|---|---|
| التواصل | `Server` بيستقبل اتصالات من `Clients` عن طريق `TCP`. | العمليات بتشارك مساحة ذاكرة باستخدام `Win32 File Mapping`. |
| مكان التشغيل | ينفع على نفس الجهاز أو أجهزة مختلفة على الشبكة. | على نفس الجهاز، وجوه نفس جلسة `Windows` مع أسماء الموارد الحالية. |
| نقل الرسائل | الرسالة بتتبعت عبر `Sockets`، و`Server` بيوزعها على المستلمين. | كل مستلم ليه صندوق مستقل في `Shared Memory`، وبننسخ الرسالة لصناديق المستلمين. |
| التزامن | بننظم التعامل مع الاتصالات و`Threads` وبيانات المستخدمين. | بنستخدم `Mutex` لحماية البيانات، و`Semaphores` لمتابعة الأماكن الفاضية والرسائل الجاهزة. |

`Shared Memory` بتسمح بنقل محلي سريع من غير المرور بمسار الشبكة. المقارنة العملية للأداء محتاجة قياس بعد اكتمال النظامين.

المتاح للبناء دلوقتي هو `Static Library` اسمها `shm_mock_core`. دي بتستخدم `shm/mock_core.cpp` لمحاكاة الصناديق والتزامن بين `Threads` جوه عملية واحدة. ملفات `Session Layer` و`SharedMemBackend` وتنفيذ `Win32` الحقيقي لسه هتتضاف بعدين. البناء الحالي مش بيطلع برنامج دردشة قابل للتشغيل.

## هيكل المشروع

| المجلد | دوره |
|---|---|
| `common/` | التعريفات المشتركة، زي `ChatMessage` وحدود المستخدمين والرسائل، وواجهة `ChatBackend` اللي واجهة المستخدم هتتعامل معاها. |
| `shm/` | تصميم وتنفيذ `System B`. فيه عقد الدوال في `shm/shm_core.h`، والمحاكاة الحالية في `shm/mock_core.cpp`، وإعداد بناء `shm_mock_core`. |
| `socket/` | مكان تنفيذ `System A` وأجزاء `Server` و`Clients`. |
| `gui/` | مكان واجهة المستخدم للنظامين، ومعاه مكتبة `Dear ImGui` في `gui/third_party/imgui/`. |
| `docs/` | شرح التصميم في `docs/SHM_DESIGN.md`، واتفاق الرسائل في `docs/PROTOCOL.md`، وتقارير الأعضاء في `docs/report/`. |

## تجهيز بيئة العمل على `Windows`

### تثبيت الأدوات

افتح `PowerShell`، وثبّت `MinGW-w64` بنسخة `POSIX`، ومعاه `CMake` و`Ninja` باستخدام `winget`:

```powershell
winget install --exact --id BrechtSanders.WinLibs.POSIX.UCRT
winget install --exact --id Kitware.CMake
winget install --exact --id Ninja-build.Ninja
```

اقفل المحرر وكل نوافذ `Terminal` وافتحهم تاني، عشان يشوفوا التغييرات في `PATH`. اتأكد إن الأدوات متاحة:

```powershell
g++ --version
cmake --version
ninja --version
```

لو أداة مش متاحة، اتأكد إن مجلدها موجود في `PATH`. بالنسبة لـ`MinGW-w64`، المطلوب مجلد `bin` اللي جواه `g++.exe` و`gcc.exe`. استخدم نسخة `POSIX` عشان تدعم التزامن المستخدم في المحاكاة، وخلي أدوات نفس النسخة هي اللي متاحة للمحرر والبناء.

### تجهيز `VS Code` أو `Antigravity IDE`

افتح جذر المشروع، اللي فيه `CMakeLists.txt`. ثبّت إضافة `CMake Tools` وإضافة `clangd` لو المحرر بيدعمهم، واتأكد إن برنامج `clangd` متثبت ومتاح للإضافة.

من إعدادات المستخدم في المحرر، خلّي `cmake.generator` قيمته `Ninja`، و`cmake.buildDirectory` قيمته `${workspaceFolder}/build`. الإعدادات دي محلية لكل عضو، ومش بنرفع ملفات إعدادات المحرر للمشروع.

افتح قائمة الأوامر باستخدام `Ctrl+Shift+P`، واختار `CMake: Select a Kit`. اختار `GCC` أو `MinGW` اللي بيشير لنفس `g++.exe` بتاع نسخة `MinGW-w64` اللي ثبّتها. بعد كده شغّل `CMake: Configure`، ثم `CMake: Build`. لو أوامر الإضافة مش متاحة في المحرر، نفّذ أوامر البناء اللي تحت من `Terminal`.

لو `build/` متجهّز من قبل باستخدام `Generator` أو `Compiler` مختلف، امسح مجلد البناء المحلي بس وأعد التجهيز. ماينفعش تغيّر الأدوات فوق نفس `CMakeCache.txt` القديم.

### التجهيز والبناء من `Terminal`

من جذر المشروع، نفّذ:

```powershell
cmake -S . -B build -G Ninja
cmake --build build
```

لو عندك أكتر من `Compiler` وعايز تحدد نسخة `MinGW-w64` صراحةً، استخدم الأمر ده في مجلد بناء جديد أو بعد إزالة مجلد البناء القديم:

```powershell
cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=g++
cmake --build build
```

`CMake` بيبني `shm_mock_core` من `shm/mock_core.cpp`، وبيربطها بـ`common_headers` و`Threads::Threads`. كمان بيولّد `build/compile_commands.json` عشان `clangd` يعرف `Compiler` المستخدم ومسارات الملفات وإصدار `C++`.

ملف `.clangd` الموجود في جذر المشروع بيوجّه `clangd` لمجلد `build/` تلقائيًا. مش محتاج تنسخ `compile_commands.json` للجذر. لو ظهرت أخطاء في `shm/shm_core.h` أو `shm/mock_core.cpp` قبل التجهيز، كمّل `CMake: Configure` بنجاح، وبعدها أعد تشغيل `clangd` من المحرر لو لسه بيعرض نتائج قديمة.

نجاح البناء هنا معناه إن مكتبة المحاكاة اتجمّعت. تجربة أكتر من برنامج مستقل هتحتاج تنفيذ `Win32` الحقيقي؛ المحاكاة الحالية بتشارك حالتها جوه عملية واحدة بس.

## توزيع الأدوار

| العضو | المسؤولية |
|---|---|
| عبد الرحمن | `Sync Core` في `shm_core`: الذاكرة والتزامن ودوال التسجيل والصناديق. |
| أحمد | `Session Layer` في `shm_session` و`SharedMemBackend`: الدخول والخروج وتوزيع الرسائل وربطها بواجهة `ChatBackend`. |
| آلاء | جزء من `System A (Sockets)`. |
| بسملة | جزء من `System A (Sockets)`. |
| رضوى | واجهة المستخدم في `gui/` وربطها بواجهة `ChatBackend`. |

أحمد يقدر يطوّر طبقته قدّام عقد الدوال في `shm/shm_core.h` باستخدام المحاكاة، وعبد الرحمن يطوّر التنفيذ الحقيقي لنفس العقد. كل طرف يلتزم بحدود الملفات المتفق عليها، وأي تغيير في الواجهة المشتركة يتناقش قبل التنفيذ. تفاصيل الحدود موجودة في `docs/SHM_DESIGN.md`.

## الشغل بالتوازي باستخدام `Git`

`dev` هو مكان تجميع شغل الفريق وتجربته. كل عضو بيشتغل على فرع من `feature/*`، زي `feature/shm-core` أو `feature/shm-session` أو `feature/sockets` أو `feature/gui`. كده كل واحد يقدر يحفظ ويرفع شغله من غير ما يغيّر شغل الباقيين لحد المراجعة والدمج.

قبل بداية شغل جديد، اتأكد إن تغييراتك المحلية محفوظة، وبعدها حدّث `dev` واعمل فرعك. ده مثال لفرع أحمد:

```powershell
git status
git switch dev
git pull --ff-only origin dev
git switch -c feature/shm-session
```

ارفع الملفات الخاصة بمهمتك بس. المثال ده لحفظ تقرير أحمد على نفس الفرع:

```powershell
git add docs/report/report_ahmed.md
git commit -m "docs: update shared memory session report"
git push -u origin feature/shm-session
```

افتح `Pull Request` من فرعك إلى `dev`. قبل الدمج، حدّث فرعك بتغييرات `dev`، وحل أي تعارض في ملفاتك، وجرّب البناء. قلّل تعديل الملفات المشتركة في نفس الوقت، خصوصًا `common/` وعقد `shm/shm_core.h` وإعدادات البناء، واتفق مع صاحب الجزء قبل تغييرها.

`main` بيستقبل النسخة اللي الفريق جرّبها واتفق عليها من `dev`. التجميع المعتاد بيتم بالمراجعة من `feature/*` إلى `dev`؛ أي تعديل مباشر على `dev` يبقى بتكليف واضح من الفريق.

ملفات البناء وإعدادات المحرر بتفضل محلية. `.gitignore` بيتجاهل `build/` و`cmake-build-*/` و`out/` و`compile_commands.json` و`.cache/` ومجلد `.clangd/`، وكمان `.vscode/` و`.idea/` وملفات `CMakePresets.json` و`CMakeUserPresets.json`. ملف `.clangd` نفسه متتبع في `Git` لأنه إعداد مشترك للمشروع.

قبل أي `commit`، راجع الملفات اللي هتترفع:

```powershell
git status
git diff --cached
```
