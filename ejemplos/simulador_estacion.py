#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
simulador_estacion.py — Simula la estación exterior para probar la API / BD / frontend.

Genera lecturas realistas (ambiente + luz de dos canales) y las envía por HTTP al
mismo endpoint que el equipo real. Útil para desarrollar y validar el backend
sin tener el hardware a mano.

Uso:
    python simulador_estacion.py --url https://<host>/api_recibir.php \
        --device-id exterior_01 --api-key TU_CLAVE --interval 5 --count 10

Requiere: requests  (pip install requests)
"""

import argparse
import json
import math
import random
import sys
import time
import urllib.request


def generar_lectura(device_id: str, api_key: str, uptime_s: int, boot_count: int) -> dict:
    """Genera una lectura exterior realista."""

    # --- Ambiente: temperatura diurna suave + humedad ---
    temperatura = round(18.0 + 6.0 * math.sin(uptime_s / 3600.0) + random.uniform(-0.4, 0.4), 1)
    humedad = round(65.0 - 12.0 * math.sin(uptime_s / 3600.0) + random.uniform(-2, 2), 1)
    humedad = max(0.0, min(100.0, humedad))

    # --- Luz: ciclo día/noche + nubes ---
    base_luz = max(0.0, math.sin(uptime_s / 3600.0))          # 0..1 (día)
    nubes = random.uniform(0.4, 1.0)                            # cielo parcial
    full_spectrum = int(40000 * base_luz * nubes * random.uniform(0.85, 1.0))
    full_spectrum = max(0, min(65535, full_spectrum))

    # El infrarrojo es una FRACCIÓN del compuesto (ratio_ir típico 0.1-0.5)
    ratio_ir = random.uniform(0.12, 0.42) if base_luz > 0.05 else random.uniform(0.15, 0.35)
    infrared = int(full_spectrum * ratio_ir)
    infrared = max(0, min(65535, infrared))

    # Lux aproximado (para el simulador basta una escala razonable)
    luminosity = int(full_spectrum * 0.30)

    saturado = full_spectrum >= 65535 or infrared >= 65535

    return {
        "device_id": device_id,
        "api_key": api_key,
        "sensor_readings": [
            {
                "ambient": {"temperature": temperatura, "humidity": humedad},
                "luminosity": luminosity,
                "infrared": infrared,
                "full_spectrum": full_spectrum,
                "light_sensor": {
                    "saturated": saturado,
                    "gain": 16,
                    "integration": 1010,
                    "scale": 1.0,
                },
                "timestamp": uptime_s,
                "uptime_s": uptime_s,
                "diagnostics": {
                    "firmware": "1.0.0-sim",
                    "reset_reason": "POWERON",
                    "boot_count": boot_count,
                    "power_on": boot_count,
                    "brownout": 0,
                    "crash_panic": 0,
                    "wdt_reset": 0,
                    "sw_reset": 0,
                    "upload_ok": uptime_s // 600,
                    "upload_fail": 0,
                    "read_ok": uptime_s // 600,
                    "read_fail": 0,
                    "free_heap": random.randint(150000, 200000),
                    "min_free_heap": 140000,
                    "rssi": random.randint(-75, -45),
                },
            }
        ],
    }


def enviar(url: str, payload: dict, timeout: int = 10) -> tuple[int, str]:
    data = json.dumps(payload).encode("utf-8")
    req = urllib.request.Request(
        url, data=data, headers={"Content-Type": "application/json"}, method="POST"
    )
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            return resp.status, resp.read().decode("utf-8", "replace")
    except urllib.error.HTTPError as e:
        return e.code, e.read().decode("utf-8", "replace")
    except Exception as e:  # red / timeout
        return -1, str(e)


def main() -> int:
    ap = argparse.ArgumentParser(description="Simula la estación exterior FITBA 2025.")
    ap.add_argument("--url", required=True, help="URL del endpoint (api_recibir.php)")
    ap.add_argument("--device-id", default="exterior_01")
    ap.add_argument("--api-key", default="tu_api_key_secreta")
    ap.add_argument("--interval", type=float, default=5.0, help="segundos entre envíos")
    ap.add_argument("--count", type=int, default=10, help="cantidad de lecturas (0 = infinito)")
    ap.add_argument("--uptime-start", type=int, default=172800)
    args = ap.parse_args()

    uptime = args.uptime_start
    boot_count = 42
    enviadas = 0

    print(f"[SIM] Enviando a {args.url}")
    print(f"[SIM] device_id={args.device_id} | intervalo={args.interval}s | "
          f"cantidad={'infinito' if args.count == 0 else args.count}")
    print("-" * 60)

    while args.count == 0 or enviadas < args.count:
        payload = generar_lectura(args.device_id, args.api_key, uptime, boot_count)
        amb = payload["sensor_readings"][0]["ambient"]
        luz = payload["sensor_readings"][0]

        code, body = enviar(args.url, payload)
        ok = "OK " if code == 200 else "ERR"
        print(f"[{ok}] HTTP {code} | T={amb['temperature']}C H={amb['humidity']}% | "
              f"lux={luz['luminosity']} comp={luz['full_spectrum']} ir={luz['infrared']}")

        enviadas += 1
        uptime += int(args.interval)
        if args.count == 0 or enviadas < args.count:
            time.sleep(args.interval)

    print("-" * 60)
    print(f"[SIM] Fin. {enviadas} lecturas enviadas.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
