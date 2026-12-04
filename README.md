# Прогноз волатильности акций Мосбиржи: HAR против наивной модели
![CI](https://github.com/VacheslavSamoletov/C-SoftwareEngineering-Project-Stub/actions/workflows/ci.yml/badge.svg)

Учебный проект курса «Программная инженерия и C++ для количественного анализа
и алгоритмической торговли» (Вега Институт, 2026).

Консольная программа на C++17. По минутным свечам акций Мосбиржи (ISS API)
она считает дневную **реализованную волатильность** (RV) — сумму квадратов
пятиминутных лог-доходностей внутри окна 10:00–18:40 МСК — и прогнозирует её
на следующий торговый день моделью **HAR** (Corsi, 2009). Нижняя планка —
наивный прогноз «завтра как сегодня». Прогнозы сравниваются вне выборки
на скользящем окне по функциям потерь MSE и QLIKE.

> **Статус:** в разработке. Сейчас делается урезанная версия (MVP): HAR и
> наивная модель. GARCH(1,1) и тест Диболда—Мариано — следующий этап.
> Ниже помечено, что уже работает.

## Как это устроено

```
tools/fetch_iss.py          ISS Мосбиржи ──► data/raw/ТИКЕР_1m.csv   (снимок)
build/main run          снимок ──► очистка ──► RV ──► HAR / наивная
                               ──► скользящее окно ──► forecasts.csv, metrics.csv
```

Ядро (`src/core/`) не зависит от ввода-вывода; чтение и запись файлов —
в адаптерах (`src/adapters/`). Принятые решения — в `docs/adr/`, факты
о данных — в [`docs/data-recon.md`](docs/data-recon.md).

## Структура

| Папка | Содержимое |
|---|---|
| `src/core/` | ядро: RV, МНК, модели, оценка прогнозов; без ввода-вывода |
| `src/adapters/` | чтение CSV-снимка, запись результатов |
| `src/app/`, `src/main.cpp` | сценарий `run` и точка входа |
| `tests/` | unit-тесты (GoogleTest), `tests/data/` — тестовые CSV |
| `benchmarks/` | бенчмарки (Google Benchmark) |
| `tools/` | Python-скрипты: выгрузка данных из ISS |
| `docs/` | требования, разведка данных, ADR |

## Сборка и тесты ✅

Требования: CMake ≥ 3.16, компилятор с C++17 (проверено на GCC 13), Ninja.

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

## Данные ✅

Снимок минутных свечей выгружается скриптом (нужен только Python 3,
без сторонних пакетов). Сертификат `iss.moex.com` выдан УЦ Минцифры,
поэтому корневой сертификат передаётся явно; скачать его можно
с официальной страницы gosuslugi.ru/crt:

```bash
mkdir -p ~/certs && curl -sS -o ~/certs/russian_trusted_root_ca.pem \
    https://gu-st.ru/content/lending/russian_trusted_root_ca_pem.crt
python3 tools/fetch_iss.py --tickers SBER GAZP --from 2023-12-01 --till 2026-11-30 \
    --cacert ~/certs/russian_trusted_root_ca.pem
```

Результат — `data/raw/SBER_1m.csv` и т. д. Каталог `data/` в git не хранится.

## Запуск прогноза 🚧

В разработке: `./build/main run` по снимку из `data/raw/`.

## Бенчмарк ✅

```bash
./build/benchmarks/gbm_bench
```

## Документация

Doxygen-документация: https://vacheslavsamoletov.github.io/C-SoftwareEngineering-Project-Stub/
