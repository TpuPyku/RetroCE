# VestaPad.dll — драйвер USB-геймпада для ГУ

Клиент класса HID для USB-стека Windows CE 6 ГУ: системный `USBHID.DLL` грузит его, когда вставлен геймпад
(usage 1:5) или джойстик (1:4). Работает внутри ОС (диспетчер устройств, режим ядра), поэтому правила: никогда не
блокировать, не падать, не течь; при любом сомнении — отказ от подключения (ОС тогда просто не трогает устройство).

## Регистрация

`HKLM\Drivers\HID\LoadClients\Default\Default\1_5\VestaPad` и `...\1_4\VestaPad`, значение `DLL` = полный путь
к `VestaPad.dll`. Реестр ГУ новый при каждой загрузке, поэтому ключ пишет **RetroCE при каждом запуске**
(`RetroCE.ini` `pad_driver=0` — ключи удаляются). Драйвер ищется в момент подключения устройства: геймпад,
вставленный до запуска RetroCE, надо вынуть и вставить снова.

## Интерфейс (проверен по прошивке ГУ)

Сверено дизассемблированием `USBHID.DLL`, `MOUHID.DLL`, `KBDHID.DLL`, `hidparse.dll` из дампа ГУ:

- `USBHID` вызывает `HIDDeviceAttach(hDevice, pHidFuncs, pDriverSettings, pPreparsedData, &pvNotify, 0)`
  (через `LoadDriver` + `GetProcAddressW`) и при отключении `HIDDeviceNotifications(HID_CLOSE_DEVICE = 1, 0,
  pvNotify)`.
- `HID_FUNCS`: `dwCount` = 0x1C, затем `GetReport`, `SetReport`, `GetInterruptReport` (+0x0C), `GetString`,
  `GetQueueSize`, `SetQueueSize`. `GetInterruptReport(dev, buf, cb, &got, hCancel, timeout)` возвращает код
  ошибки (0 — успех); `MOUHID` зовёт его с `INFINITE`.
- `HID_DRIVER_SETTINGS`: VID, PID, release, интерфейс, коллекция, usage page, usage (только для журнала).
- `hidparse.dll` есть на ГУ, экспортирует `HidP_*` (`MOUHID` его импортирует). На CE **`HidP_Input` = 1**
  (на ПК 0). `HIDP_CAPS` (0x40 байт) и `HIDP_VALUE_CAPS` — та же раскладка, что на ПК (LogicalMin +0x28,
  LogicalMax +0x2C, UsageMin +0x38). Длина отчёта для `HidP_GetUsages`/`GetUsageValue` = `InputReportByteLength`.
- Драйвер режима ядра CE 6 связывается с `k.coredll.dll`: все 51 импорт VestaPad.dll в нём есть (проверено по
  дампу). `hidparse.dll` грузится при работе (`LoadLibrary`), так что DLL импортирует только COREDLL.

## Как работает

1. Подключение: проверка аргументов и `dwCount`; разбор раскладки (VestaCore `vpadhid` `PadLayoutMake`: кнопки страницы 9,
   оси X/Y/Z/Rx/Ry/Rz, газ/тормоз, крестовина-hat, любая кнопка страницы 0x0C — «Home») в `__try`; событие отмены;
   слот — первый свободный из четырёх (`VPAD_SLOTS`, занят через `InterlockedExchange`), общая память VestaCore
   `vpad` слота: `VestaPad` (первый — прежнее имя, старые читатели видят первый геймпад), `VestaPad2`…`VestaPad4`
   (`VPadShmName`, `VPadPublishSlot`). Все слоты заняты — отказ от подключения.
2. Поток чтения на каждый геймпад: `GetInterruptReport(..., hCancel, INFINITE)` → разбор в `__try` → `VPadPut` (seqlock).
3. Отключение: событие отмены; поток на выходе пишет «не подключён», кнопки отпущены, hat -1 (у читателя не
   остаётся зажатых кнопок), слот освобождается (следующий вставленный геймпад займёт его); ожидание потока 3 с; не вышел — DLL закрепляется (`LoadLibrary` на себя) и контекст
   не освобождается (утечка лучше падения ОС).

Журнал — только при `\SDMMC\VestaLogs.on`, только на сменный носитель (`VestaLogs\VestaPad_*.log`): подключение,
caps, первые 12 отчётов (сырые байты и разбор), номер слота («attached: pad N», «closed: pad N»).

## Два геймпада

Игроки — подключённые слоты по порядку: первый занятый — игрок 1, второй — игрок 2. Выдернули первый, второй
остался — он становится игроком 1, пока первый не вставят снова (тогда тот займёт слот 1). ПК-сборка
(VestaCore `vpadpc`) делает то же через Windows HID: до двух устройств, поток на каждое, новые ищутся каждые 2 с.

## Проверено / нет

- Проверено: слоты — `test_vpad` (VestaCore) и `test_retroce` (два слота на записи PXN-9613, освобождение);
  разбор на записи PXN-9613 (VestaCore `test_vpadhid`, 415 отчётов), ПК-версия с настоящим PXN-9613
  через Windows HID (тот же `vpadhid`). Запись драйвера в реестр — VestaCore `vpadcfg` `VPadDriverSet` (одна на все
  игры; RetroCE пишет свой путь при каждом запуске, DoomCE — только если записи нет), импорты, экспорты.
- Не проверено на ГУ: два геймпада одновременно, загрузка драйвера `USBHID`-ом, видимость общей памяти из режима ядра в RetroCE, задержка.
  Первый же журнал `VestaPad_*.log` с ГУ это покажет.
