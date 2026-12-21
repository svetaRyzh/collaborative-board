# Collaborative Space — совместная интерактивная доска

Учебный клиент-серверный проект по дисциплине «Проектирование и разработка многопользовательских игр и клиент-серверных систем».

**Автор:** Рыжих С. А., группа ИКБО-22-23.

В репозитории находятся исходный код, документация и результаты семи практических работ, а также итоговое приложение для совместного рисования. Основная ветка `main` содержит результаты объединённых работ; остальные материалы доступны в отдельных ветках из таблицы ниже.

## Итоговый проект

[**Открыть ветку с готовой доской**](https://github.com/svetaRyzh/collaborative-board/tree/feature/collaborative-board) · [Исходный код приложения](https://github.com/svetaRyzh/collaborative-board/tree/feature/collaborative-board/board)

Collaborative Space — настольное приложение на C++ для совместной работы нескольких пользователей на одном холсте. Сервер хранит общее состояние доски, принимает изменения от клиентов и передаёт их остальным участникам.

### Возможности

- подключение нескольких клиентов к одному серверу;
- рисование линий с выбором цвета и толщины (от 1 до 24);
- отображение собственных штрихов сразу, без ожидания ответа сервера;
- синхронизация штрихов и отмена последнего собственного штриха;
- передача текущего содержимого доски при подключении нового клиента;
- подтверждение получения пакетов, повторная отправка и фильтрация дубликатов.

### Архитектура и сетевой обмен

```mermaid
flowchart LR
    C1[Клиент 1] <-->|UDP| S[Сервер]
    C2[Клиент 2] <-->|UDP| S
    S --> B[Общее состояние доски]
```

Клиент реализует графический интерфейс посредством Win32 API и GDI, а обмен данными — через Winsock 2 и UDP (порт сервера `54010`). Двоичный протокол версии 3 использует восьмибайтовый заголовок с типом сообщения, порядковым номером, размером полезной нагрузки, версией и флагом подтверждения. Предусмотрены сообщения `JOIN`, `WELCOME`, `STROKE`, `UNDO` и `ACK`.

Штрихи передаются как последовательности координат с идентификаторами автора и штриха, цветом RGB и толщиной. Клиент передаёт до 80 точек за пакет. Для операций рисования и отмены используется `ReliableChannel`: ожидание подтверждения составляет 200 мс, предусмотрено до пяти попыток отправки, включая первоначальную.

### Структура итоговой ветки

| Путь | Назначение |
| --- | --- |
| [`board/client_main.cpp`](https://github.com/svetaRyzh/collaborative-board/blob/feature/collaborative-board/board/client_main.cpp) | Интерфейс, обработка мыши и клавиатуры, отрисовка, сетевой обмен клиента |
| [`board/server_main.cpp`](https://github.com/svetaRyzh/collaborative-board/blob/feature/collaborative-board/board/server_main.cpp) | Запуск сервера, приём и отправка UDP-датаграмм |
| [`board/packets.hpp`](https://github.com/svetaRyzh/collaborative-board/blob/feature/collaborative-board/board/packets.hpp) | Форматы, сериализация и разбор сообщений |
| [`board/session.hpp`](https://github.com/svetaRyzh/collaborative-board/blob/feature/collaborative-board/board/session.hpp) | Регистрация клиентов, рассылка изменений, начальная синхронизация |
| [`board/board_state.hpp`](https://github.com/svetaRyzh/collaborative-board/blob/feature/collaborative-board/board/board_state.hpp) | Хранение, добавление и удаление штрихов |
| [`protocol/`](https://github.com/svetaRyzh/collaborative-board/tree/feature/collaborative-board/protocol) | Общие средства двоичного протокола из практических работ |
| [`reliability/`](https://github.com/svetaRyzh/collaborative-board/tree/feature/collaborative-board/reliability) | Механизмы надёжной доставки |
| [`tests/`](https://github.com/svetaRyzh/collaborative-board/tree/feature/collaborative-board/tests) | Проверки форматов пакетов, телеметрии и механизмов доставки |

### Сборка и запуск доски на Windows

Требуется компилятор C++17 (MSVC из Visual Studio с компонентами разработки классических приложений на C++). Unreal Engine и OpenSSL для данной версии доски не требуются.

Получить именно итоговую ветку:

```powershell
git clone --branch feature/collaborative-board https://github.com/svetaRyzh/collaborative-board.git
cd collaborative-board
```

В командной строке разработчика Visual Studio для x64 из корня репозитория:

```cmd
mkdir build
cl /nologo /EHsc /std:c++17 /utf-8 board\server_main.cpp /Fobuild\server.obj /Febuild\server.exe ws2_32.lib
cl /nologo /EHsc /std:c++17 /utf-8 board\client_main.cpp /Fobuild\client.obj /Febuild\client.exe ws2_32.lib user32.lib gdi32.lib
```

Запустить сервер в первом терминале PowerShell:

```powershell
.\build\server.exe
```

Во втором и третьем терминалах запустить по одному клиенту:

```powershell
.\build\client.exe 127.0.0.1 54010
```

| Управление | Действие |
| --- | --- |
| Левая кнопка мыши | Рисование |
| Клавиши `1`–`8` | Выбор цвета |
| Клавиши `+` / `-` на цифровой клавиатуре | Изменение толщины |
| `Z` | Отмена последнего собственного штриха |

Для подключения с другого компьютера указывается IPv4-адрес машины с сервером; необходимо обеспечить сетевую доступность UDP-порта `54010`.

## Практические работы

| № | Тема и выполненная работа | Ветка | Документация и результаты |
| --- | --- | --- | --- |
| 1 | **Основы UDP и проектирование протокола.** Консольный клиент и сервер на Winsock, первоначальные форматы пакетов, схема архитектуры. | [`feature/udp-echo`](https://github.com/svetaRyzh/collaborative-board/tree/feature/udp-echo) | [Архитектура](https://github.com/svetaRyzh/collaborative-board/blob/feature/udp-echo/docs/Architecture_Design.md), [спецификация протокола](https://github.com/svetaRyzh/collaborative-board/blob/feature/udp-echo/docs/Protocol_Specification.md), [исходный код](https://github.com/svetaRyzh/collaborative-board/tree/feature/udp-echo/pr1) |
| 2 | **Измерение сетевых задержек.** Обмен `PING`/`PONG`, измерение RTT и SRTT, шесть серий с эмуляцией задержки, джиттера и потерь. | [`feature/latency-measurement`](https://github.com/svetaRyzh/collaborative-board/tree/feature/latency-measurement) | [Условия эксперимента и запуск](https://github.com/svetaRyzh/collaborative-board/blob/feature/latency-measurement/docs/Experiment_Config.md), [измерения CSV](https://github.com/svetaRyzh/collaborative-board/blob/feature/latency-measurement/docs/latency_samples.csv) |
| 3 | **Надёжная доставка поверх UDP.** Подтверждения ACK, адаптивный RTO, повторная отправка, защита от дубликатов, тестовые серии и анализ. | [`feature/reliable-delivery`](https://github.com/svetaRyzh/collaborative-board/tree/feature/reliable-delivery) | [Протокол надёжной доставки и графики](https://github.com/svetaRyzh/collaborative-board/blob/feature/reliable-delivery/docs/Reliability_Protocol.md), [измерения CSV](https://github.com/svetaRyzh/collaborative-board/blob/feature/reliable-delivery/docs/reliability_samples.csv) |
| 4 | **Клиентское предсказание и серверная коррекция.** Прототип в Unreal Engine 5.9, локальное предсказание прыжка, проверка сервером, испытания T1–T5. | [`feature/prediction`](https://github.com/svetaRyzh/collaborative-board/tree/feature/prediction) | [Реализация и порядок запуска](https://github.com/svetaRyzh/collaborative-board/blob/feature/prediction/docs/Prediction_Implementation.md), [матрица испытаний и скриншоты](https://github.com/svetaRyzh/collaborative-board/blob/feature/prediction/docs/Prediction_Test_Matrix.md) |
| 5 | **Оптимизация репликации.** Сравнение сетевых профилей 50 акторов, настройка Net Update Frequency и Net Dormancy. В проведённом эксперименте средний исходящий трафик снизился на 55,5 %. | [`feature/replication-optimization`](https://github.com/svetaRyzh/collaborative-board/tree/feature/replication-optimization) | [Исходный профиль](https://github.com/svetaRyzh/collaborative-board/blob/feature/replication-optimization/docs/Replication_Baseline.md), [оптимизация и сравнение профилей](https://github.com/svetaRyzh/collaborative-board/blob/feature/replication-optimization/docs/Replication_Optimization.md) |
| 6 | **Шифрование сетевого обмена.** X25519, HKDF-SHA256 и AES-256-GCM, проверка целостности пакетов и анализ трафика в Wireshark. Облачное развёртывание описано как план. | [`feature/encryption`](https://github.com/svetaRyzh/collaborative-board/tree/feature/encryption) | [Реализация, сборка и тесты](https://github.com/svetaRyzh/collaborative-board/blob/feature/encryption/docs/Security.md), [план Cloudflare Spectrum](https://github.com/svetaRyzh/collaborative-board/blob/feature/encryption/docs/Cloudflare_Spectrum_Setup.md) |
| 7 | **Выделенный сервер и сессии.** Локальная проверка двух клиентов с отдельным серверным процессом Unreal Engine, подготовка Steam-сессий и конфигурации Docker. Публикация Steam-сессии и запуск упакованного Linux-сервера не подтверждены. | [`feature/dedicated-server`](https://github.com/svetaRyzh/collaborative-board/tree/feature/dedicated-server) | [Выделенный сервер и развёртывание](https://github.com/svetaRyzh/collaborative-board/blob/feature/dedicated-server/docs/Dedicated_Server.md), [Steam-сессии и результаты диагностики](https://github.com/svetaRyzh/collaborative-board/blob/feature/dedicated-server/docs/Steam_Sessions.md) |

### Запуск первой практической работы

В ветке [`feature/udp-echo`](https://github.com/svetaRyzh/collaborative-board/tree/feature/udp-echo) находятся консольные программы для первоначальной проверки сетевого обмена. Сборка из корня этой ветки с MinGW:

```powershell
g++ -std=c++17 pr1/server.cpp -o pr1/server.exe -lws2_32
g++ -std=c++17 pr1/client.cpp -o pr1/client.exe -lws2_32
```

Запустить `.\pr1\server.exe` в одном терминале, затем `.\pr1\client.exe` в другом. Порядок запуска последующих работ приведён в документации соответствующих веток.

## Результат и дальнейшее развитие

Итоговая доска объединяет механизмы UDP-обмена, двоичного протокола, надёжной передачи операций и синхронизации общего состояния. Совместное рисование проверено локально с двумя клиентами. Практики на Unreal Engine и эксперименты с шифрованием выполнены отдельно; их возможности не входят в текущее настольное приложение.

В дальнейшем можно добавить сохранение досок на диске, восстановление после разрыва соединения, упорядочивание фрагментов штрихов, аутентификацию и шифрование трафика.
