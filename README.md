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

> **Статус:** MVP готов — HAR и наивная модель, оценка вне выборки, выходные
> CSV. Следующий этап: GARCH(1,1) и тест Диболда—Мариано.

## Как это устроено

```
tools/fetch_iss.py          ISS Мосбиржи ──► data/raw/ТИКЕР_1m.csv   (снимок)
build/main run          снимок ──► очистка ──► RV ──► HAR / наивная
                               ──► скользящее окно ──► forecasts.csv, metrics.csv,
                                                       params.csv, data_quality.csv
```

Ядро (`src/core/`) не зависит от ввода-вывода; чтение и запись файлов —
в адаптерах (`src/adapters/`). Принятые решения — в [`docs/adr/`](docs/adr/), факты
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

## Запуск прогноза ✅

```bash
./build/main run --data data/raw --tickers SBER GAZP --out out
```

Параметры: `--window N` — длина скользящего окна в торговых днях (по умолчанию 500),
`--min-fill X` — минимальная доля минут окна 10:00–18:40 со свечой (по умолчанию 0,8),
`--out DIR` — каталог результатов (по умолчанию `out`). Справка: `./build/main run --help`.
Коды возврата: 0 — успех, 1 — ошибка прогона (например, нет файла тикера; тогда
не пишется ни один файл), 2 — неверные аргументы.

Пример консольной сводки (снимок 01.12.2023–30.11.2026, окно 500 дней):

```
SBER: RV days 756, excluded 146 (no_evening_session=4, too_few_candles=2, weekend=140), forecasts per model 256
  naive: used 256, invalid 0, MSE 8.0306e-09, QLIKE 0.2504
  har: used 256, invalid 0, MSE 7.3629e-09, QLIKE 0.2083
  HAR/naive: MSE 0.917, QLIKE 0.832
GAZP: RV days 756, excluded 146 (no_evening_session=4, too_few_candles=2, weekend=140), forecasts per model 256
  naive: used 256, invalid 0, MSE 5.7522e-08, QLIKE 0.3068
  har: used 256, invalid 0, MSE 4.2990e-08, QLIKE 0.2082
  HAR/naive: MSE 0.747, QLIKE 0.679
Files written to out
```

HAR лучше наивного прогноза на обоих тикерах по обеим функциям потерь (отношение < 1).
Значимость разницы пока не проверялась: вне выборки 256 дней, тест Диболда—Мариано —
следующий этап. Полный прогон по двум тикерам (~1,6 млн минутных свечей) занимает около 1 с.

Выходные файлы (числа — `std::scientific`, 10 знаков; два запуска на одних данных дают
побитово одинаковые файлы; RV и прогнозы — в дисперсии, `*_vol_pct` — годовая волатильность
в процентах, 100·√(252·RV)):

| Файл | Строка | Колонки |
|---|---|---|
| `forecasts.csv` | прогноз одной модели на один день T | `ticker,date,model,forecast_rv,actual_rv,forecast_vol_pct,actual_vol_pct,valid,reason` — `valid` = 1/0; для некорректного прогноза (h ≤ 0, не конечен, ошибка оценки) `forecast_vol_pct` пуст, в `reason` причина |
| `metrics.csv` | модель на тикере | `ticker,model,n_used,n_invalid,mse,qlike,mse_ratio_to_naive,qlike_ratio_to_naive` — средние потери только по общим дням, где корректны все модели; отношения к наивной модели |
| `params.csv` | один параметр модели на день T | `ticker,date,model,param,value` — коэффициенты HAR `b0, bd, bw, bm` на каждом шаге окна |
| `data_quality.csv` | исключённая дата | `ticker,date,reason` — `weekend`, `no_evening_session`, `too_few_candles`, `no_open_price`, `invalid_price` |

Правила очистки, моделей и оценки описаны в [`docs/adr/`](docs/adr/).

## Бенчмарк ✅

```bash
./build/benchmarks/gbm_bench
```

## Документация

Doxygen-документация: https://vacheslavsamoletov.github.io/C-SoftwareEngineering-Project-Stub/
