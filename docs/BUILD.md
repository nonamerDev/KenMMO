# Сборка и проверка Kenshi Online

## Ubuntu x86-64 — тестовый сервер

Проверенная конфигурация — Ubuntu 26.04.1 LTS, CMake 4.2.3, GCC 15.2.0, ENet 1.3.18, spdlog 1.15.3 и nlohmann/json 3.11.3. Для Linux корневой CMake собирает Common, Server и IntegrationTest. Исходники клиентских библиотек в `lib/` не требуются.

Из корня проекта установите зависимости и соберите Release.

```bash
sudo apt install build-essential cmake python3 libenet-dev libspdlog-dev nlohmann-json3-dev
cmake -S . -B build/ubuntu -DCMAKE_BUILD_TYPE=Release
cmake --build build/ubuntu --parallel
ctest --test-dir build/ubuntu -V
```

**Вариант без sudo**, использованный на стенде. Вместо установки и конфигурации выше выполните следующие команды, затем те же сборку и CTest. Список имён пакетов относится к Ubuntu 26.04. Базовые инструменты сборки и Python уже установлены. Сохраните локальный каталог библиотек для запуска бинарных файлов.

```bash
mkdir -p build/packages
(
    cd build/packages || exit 1
    apt-get download libenet-dev libenet7 libspdlog-dev libspdlog1.15 libfmt-dev libfmt10 nlohmann-json3-dev || exit 1
    for package in *.deb; do dpkg-deb -x "$package" ../ubuntu-deps || exit 1; done
)
cmake -S . -B build/ubuntu -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$PWD/build/ubuntu-deps/usr"
```

[Тест UbuntuServer](../KenshiMP.IntegrationTest/run_linux.py) требует свободный UDP 27800 и разрешение локальных сокетов. Он создаёт временный мир, запускает сервер на 127.0.0.1 без регистрации в каталоге, выполняет 15 исходных и 2 дополнительных сценария, посылает SIGTERM и проверяет восстановление координат и привязок игроков после перезапуска. Временный каталог удаляется. Не запускайте IntegrationTest напрямую против рабочего мира. Для сборки только сервера без Python используйте `-DBUILD_TESTING=OFF` при конфигурации и `--target KenshiMP.Server` при сборке.

### Ручной запуск на Ubuntu

Из корня проекта создайте отдельный рабочий каталог. Пример создаёт новый мир при каждом выполнении блока.

```bash
server="$PWD/build/ubuntu/bin/KenshiMP.Server"
world=$(mktemp -d) || exit 1
echo "$world"
printf '%s\n' '{"bindAddress":"127.0.0.1","masterServer":"","port":27800}' > "$world/server.json"
(cd "$world" && "$server" server.json)
```

Для повторного запуска используйте последнюю строку с тем же каталогом. В консоли доступны `status`, `save` и `stop`. Журнал `KenshiOnline_Server.log` и мир `world.kmpsave` создаются в рабочем каталоге. При отсутствии или ошибке чтения конфигурации Linux-сервер завершается с ошибкой. Пустой `bindAddress` означает все интерфейсы. Для двух Windows-клиентов укажите IPv4 стенда в изолированной сети и оставьте `masterServer` пустым. Без подтверждённой аутентификации не публикуйте сервер в интернете.

## Подготовка Windows x64

Сборка Windows не проверена. Адреса пяти подмодулей восстановлены в [.gitmodules](../.gitmodules). Ревизии в Git оставлены прежними.

Понадобятся Git, Visual Studio 2022 с компонентами «Разработка классических приложений на C++», MSVC x64 и Windows SDK. Для команд с пресетами используйте CMake 3.21 или новее. Корневой [CMakeLists.txt](../CMakeLists.txt) задаёт минимум 3.20, но [файл пресетов](../CMakePresets.json) использует схему версии 3 и генератор Visual Studio 17 2022.

Выполняйте команды в PowerShell из корня репозитория. Для изолированной сборки разместите его **вне каталога игры**. Если при конфигурации на уровень выше обнаружен `kenshi_x64.exe`, после сборки [Core](../KenshiMP.Core/CMakeLists.txt) и [Server](../KenshiMP.Server/CMakeLists.txt) CMake может заменить там DLL, EXE и доступные в `dist` файлы интерфейса в `data/gui/layout`. Перед такой сборкой закройте игру и сервер, сохраните копии заменяемых файлов.

## Зависимости и проверка исходников

```powershell
git rev-parse HEAD
git ls-files --stage lib
git submodule update --init --recursive
git submodule status
cmake --version
cmake --list-presets
```

Запись с режимом `160000` указывает на конкретный коммит вложенного репозитория. Префикс `-` в выводе `git submodule status` означает, что исходники ещё не получены. Для Windows нужны следующие зависимости.

| Каталог | Проект | Использование |
|---|---|---|
| `lib/enet` | [ENet](https://github.com/lsalzman/enet) | Сетевой транспорт |
| `lib/minhook` | [MinHook](https://github.com/TsudaKageyu/minhook) | Перехват функций клиента |
| `lib/spdlog` | [spdlog](https://github.com/gabime/spdlog) | Логи |
| `lib/json` | [nlohmann/json](https://github.com/nlohmann/json) | Конфигурация и состояние мира |

`lib/imgui` также записан в Git, но корневой CMake не подключает его через `add_subdirectory`. Установка пакетов через [setup.bat](../setup.bat) не создаёт ожидаемые деревья исходников.

Проверка структуры и ревизий для библиотек, загруженных через Git, выполняется так

```powershell
foreach ($dir in 'lib/enet','lib/minhook','lib/spdlog','lib/json') {
    if (!(Test-Path "$dir/CMakeLists.txt")) { throw "Missing $dir/CMakeLists.txt" }
    $expected = git rev-parse "HEAD:$dir"
    $actual = git -C $dir rev-parse HEAD
    if ($actual -ne $expected) { throw "$dir revision mismatch" }
}
```

## Сборка Windows

Для Release выберите полную сборку либо конкретные цели после конфигурации

```powershell
cmake --preset x64-release
cmake --build --preset release --parallel
```

```powershell
cmake --build build --config Release --target KenshiMP.Server
cmake --build build --config Release --target KenshiMP.Core
cmake --build build --config Release --target KenshiMP.UnitTest KenshiMP.IntegrationTest
```

Сборка отдельной цели всё равно требует конфигурации всего проекта. Основные результаты находятся в `build/bin/Release`, библиотеки — в `build/lib/Release`. Решение Visual Studio создаётся в `build/KenshiMP.sln`.

Для отладочной конфигурации используйте отдельное дерево

```powershell
cmake --preset x64-debug
cmake --build --preset debug --parallel
```

Результат находится в `build-debug/bin/Debug`. Проект использует C++17 и задаёт `_ITERATOR_DEBUG_LEVEL=0` даже в Debug для совместимости контейнеров с библиотеками игры. При смене генератора используйте новый каталог сборки. Пресет VS 2019 разделяет каталог `build` с VS 2022.

## Сервер и тесты на Windows

**Запускайте сетевые тесты в изолированной среде с тестовым миром.** При старте [сервер](../KenshiMP.Server/server.cpp) пытается открыть порт через UPnP, а при неудаче добавить правило Windows Firewall. Это касается и тестов, запускающих сервер автоматически.

Выделенный сервер запускается отдельно от игры. Из каталога с собранными бинарными файлами выполните `.\KenshiMP.Server.exe .\server.json`. [Точка входа](../KenshiMP.Server/main.cpp) принимает путь к конфигурации первым аргументом. При ошибке загрузки сервер пытается записать значения по умолчанию. Сохраните резервную копию существующей конфигурации. Относительные пути зависят от рабочего каталога. По умолчанию используются UDP 27800, мир `world.kmpsave` и журнал `KenshiOnline_Server.log`. Для штатной остановки используйте Ctrl+C.

Перед интеграционным тестом остановите ранее запущенный сервер. Команды из корня проекта

```powershell
Push-Location .\build\bin\Release
try {
    .\KenshiMP.UnitTest.exe
    if ($LASTEXITCODE -ne 0) { throw "UnitTest failed" }
    .\KenshiMP.IntegrationTest.exe "$PWD\KenshiMP.Server.exe"
    if ($LASTEXITCODE -ne 0) { throw "IntegrationTest failed" }
} finally {
    Pop-Location
}
```

- [UnitTest](../KenshiMP.UnitTest/CMakeLists.txt) компилирует часть кода клиента прямо в тестовую программу. [build.bat](../build.bat) выводит предупреждение при провале этого теста и всё равно может сообщить об успешной сборке.
- [IntegrationTest](../KenshiMP.IntegrationTest/main.cpp) на Windows сам запускает сервер из указанного каталога и подключается к стандартному порту на localhost. Проверьте конфигурацию рядом с EXE. Обмен пакетами не подтверждает изменения внутри игры.
- [LiveTest](../KenshiMP.LiveTest/main.cpp) требует отдельной подготовки игровой установки. Посмотрите параметры через `KenshiMP.LiveTest.exe --help`. Режим `--dual` использует игру и тестового бота. Для проверки отображения персонажей на обоих клиентах нужны две игровые сессии.

Сохраняйте SHA, версии инструментов, журнал сборки, коды возврата и результаты отдельных проверок. Используйте свежие бинарные файлы из выбранной конфигурации.
