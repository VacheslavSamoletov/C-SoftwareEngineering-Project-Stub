#!/usr/bin/env python3
"""Выгрузка минутных свечей акций из ISS Мосбиржи в CSV-снимок.

Скрипт — временный источник данных (сокращение №4 из методички): программа
на C++ читает только снимок. Факты об ISS, на которые он опирается, описаны
в docs/data-recon.md:

* свечи отдаются страницами по 500 строк, следующая страница — параметр start;
  страница короче 500 строк — последняя;
* колонки берутся по названиям из ответа, а не по позициям
  (порядок в ISS: open, close, high, low, value, volume, begin, end);
* сертификат iss.moex.com выдан УЦ Минцифры, поэтому корень передаётся явно
  через --cacert; проверка сертификата не отключается.

Пример:
    python3 tools/fetch_iss.py --tickers SBER GAZP --from 2023-12-01 \
        --till 2026-11-30 --cacert ~/certs/russian_trusted_root_ca.pem

Результат: по файлу на тикер, data/raw/SBER_1m.csv с колонками
    begin,open,high,low,close,volume,value
Время в ISS московское; строки отсортированы по begin, дубликаты удалены.

Каждый скачанный месяц сразу сохраняется в кэш data/raw/.cache/ТИКЕР/
(файл на месяц; имя — даты начала и конца отрезка).
При перезапуске готовые месяцы берутся из кэша, а не скачиваются заново,
так что обрыв связи стоит одного месяца, а не всей выгрузки. Чтобы скачать
месяц заново, удалите его файл из кэша. Используется только стандартная
библиотека Python.
"""

from __future__ import annotations

import argparse
import csv
import datetime as dt
import http.client
import json
import os
import ssl
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path

ISS_URL = (
    "https://iss.moex.com/iss/engines/stock/markets/shares/boards/{board}"
    "/securities/{ticker}/candles.json"
)
PAGE_SIZE = 500
REQUIRED_COLUMNS = ("begin", "open", "high", "low", "close", "volume", "value")
OUTPUT_COLUMNS = REQUIRED_COLUMNS


def month_chunks(start: dt.date, end: dt.date):
    """Делит [start, end] на отрезки не длиннее календарного месяца."""
    cur = start
    while cur <= end:
        if cur.month == 12:
            next_month = dt.date(cur.year + 1, 1, 1)
        else:
            next_month = dt.date(cur.year, cur.month + 1, 1)
        chunk_end = min(next_month - dt.timedelta(days=1), end)
        yield cur, chunk_end
        cur = chunk_end + dt.timedelta(days=1)


def fetch_page(url: str, ctx: ssl.SSLContext, retries: int, pause: float) -> dict:
    """Один HTTP-запрос с повторами при сетевых сбоях и ответах 5xx/429."""
    last_error: Exception | None = None
    for attempt in range(1, retries + 1):
        try:
            with urllib.request.urlopen(url, context=ctx, timeout=30) as resp:
                return json.load(resp)
        except urllib.error.HTTPError as e:
            if e.code < 500 and e.code != 429:
                raise  # 4xx, кроме 429, — ошибка запроса, повтор не поможет
            last_error = e
        except (urllib.error.URLError, http.client.HTTPException, OSError,
                json.JSONDecodeError) as e:
            # URLError: DNS/connection; HTTPException: e.g. IncompleteRead when
            # the connection drops mid-response; OSError: resets, TLS, timeouts.
            last_error = e
        wait = pause * 2 ** attempt
        print(f"    сбой ({last_error}), повтор {attempt}/{retries} через {wait:.1f} с",
              file=sys.stderr)
        time.sleep(wait)
    raise RuntimeError(f"не удалось получить {url}: {last_error}")


def parse_candles(payload: dict) -> list[dict]:
    """Достаёт свечи из ответа ISS, сверяя названия колонок."""
    try:
        block = payload["candles"]
        columns, data = block["columns"], block["data"]
    except (KeyError, TypeError) as e:
        raise ValueError(f"в ответе ISS нет блока candles: {e}") from e
    missing = [c for c in REQUIRED_COLUMNS if c not in columns]
    if missing:
        raise ValueError(f"в ответе ISS нет колонок {missing}; пришли {columns}")
    idx = {name: columns.index(name) for name in REQUIRED_COLUMNS}
    return [{name: row[i] for name, i in idx.items()} for row in data]


def fetch_range(ticker: str, board: str, start: dt.date, end: dt.date,
                ctx: ssl.SSLContext, pause: float, retries: int) -> list[dict]:
    """Все минутные свечи тикера за [start, end], постранично."""
    base = ISS_URL.format(board=board, ticker=ticker)
    rows: list[dict] = []
    offset = 0
    while True:
        url = (f"{base}?from={start.isoformat()}&till={end.isoformat()}"
               f"&interval=1&start={offset}")
        page = parse_candles(fetch_page(url, ctx, retries, pause))
        rows.extend(page)
        time.sleep(pause)
        if len(page) < PAGE_SIZE:
            return rows
        offset += PAGE_SIZE


def write_csv(path: Path, rows: list[dict]) -> int:
    """Сортирует по времени, удаляет дубликаты по begin, пишет CSV.

    Пишет во временный файл и переименовывает: оборванная запись не оставляет
    полуфайла, который при перезапуске приняли бы за готовый.
    """
    unique = {r["begin"]: r for r in rows}
    ordered = [unique[k] for k in sorted(unique)]
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_name(path.name + ".tmp")
    with tmp.open("w", newline="", encoding="utf-8") as f:
        w = csv.writer(f, lineterminator="\n")
        w.writerow(OUTPUT_COLUMNS)
        for r in ordered:
            w.writerow([r[c] for c in OUTPUT_COLUMNS])
    os.replace(tmp, path)
    return len(ordered)


def read_csv(path: Path) -> list[dict]:
    """Читает CSV, записанный write_csv (кэш месяца)."""
    with path.open(newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f))


def main(argv: list[str] | None = None) -> int:
    p = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    p.add_argument("--tickers", nargs="+", required=True, help="например: SBER GAZP")
    p.add_argument("--from", dest="date_from", required=True, help="ГГГГ-ММ-ДД")
    p.add_argument("--till", dest="date_till", required=True, help="ГГГГ-ММ-ДД")
    p.add_argument("--cacert", required=True,
                   help="корневой сертификат Минцифры (PEM)")
    p.add_argument("--board", default="TQBR")
    p.add_argument("--out", default="data/raw", help="каталог для CSV")
    p.add_argument("--pause", type=float, default=0.3, help="пауза между запросами, с")
    p.add_argument("--retries", type=int, default=5)
    args = p.parse_args(argv)

    start = dt.date.fromisoformat(args.date_from)
    end = dt.date.fromisoformat(args.date_till)
    if start > end:
        p.error("--from позже --till")
    cafile = Path(args.cacert).expanduser()
    if not cafile.is_file():
        p.error(f"нет файла сертификата: {cafile}")
    ctx = ssl.create_default_context(cafile=str(cafile))

    for ticker in args.tickers:
        print(f"{ticker}: {start} — {end}")
        cache_dir = Path(args.out) / ".cache" / ticker
        rows: list[dict] = []
        for a, b in month_chunks(start, end):
            # Partial months at the edges get their own cache key, so a run with
            # other --from/--till never reuses an incomplete month by mistake.
            key = f"{a:%Y-%m-%d}_{b:%Y-%m-%d}"
            cached = cache_dir / f"{key}.csv"
            if cached.is_file():
                chunk = read_csv(cached)
                print(f"  {a:%Y-%m}: {len(chunk)} свечей (из кэша)")
            else:
                chunk = fetch_range(ticker, args.board, a, b, ctx, args.pause, args.retries)
                if b < dt.date.today():  # today's candles are still coming in
                    write_csv(cached, chunk)
                print(f"  {a:%Y-%m}: {len(chunk)} свечей")
            rows.extend(chunk)
        out = Path(args.out) / f"{ticker}_1m.csv"
        n = write_csv(out, rows)
        print(f"  записано {n} строк в {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
