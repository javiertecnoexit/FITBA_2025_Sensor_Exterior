# Ejemplos

Recursos para probar el backend (API, base de datos y frontend) **sin necesidad
del hardware**.

| Archivo | Qué es |
|---|---|
| `payload_completo.json` | Ejemplo del JSON completo que envía la estación exterior |
| `payload_minimo.json` | Mínimo aceptable por la API (campos indispensables) |
| `simulador_estacion.py` | Simulador por HTTP: genera lecturas realistas y las envía al endpoint |

---

## Payloads

- `payload_completo.json` — referencia exacta del contrato (ver [`../docs/API.md`](../docs/API.md)).
- `payload_minimo.json` — lo indispensable: `device_id`, `api_key`, `ambient`,
  `luminosity`, `timestamp`.

> Nota: la estación **no tiene reloj**. `timestamp`/`uptime_s` son segundos desde
> el arranque; la fecha real la asigna la API al recibir la petición.

---

## Simulador

Genera lecturas exterior realistas (ambiente + luz de dos canales con ciclo
día/noche y nubes) y las envía por POST al endpoint. Útil para desarrollar y
validar la API, el esquema de BD y el dashboard.

```bash
pip install requests   # (opcional; el script usa urllib por defecto)
python simulador_estacion.py --url https://<host>/api_recibir.php \
    --device-id exterior_01 --api-key TU_CLAVE --interval 5 --count 10
```

Parámetros:

| Flag | Descripción | Defecto |
|---|---|---|
| `--url` | Endpoint `api_recibir.php` | *(requerido)* |
| `--device-id` | Identificador del equipo | `exterior_01` |
| `--api-key` | Clave de autenticación | `tu_api_key_secreta` |
| `--interval` | Segundos entre envíos | `5` |
| `--count` | Cantidad de lecturas (`0` = infinito) | `10` |
| `--uptime-start` | Segundos de uptime iniciales | `172800` |

El simulador imprime por consola el código HTTP y los valores enviados, para
verificar de un vistazo que la API responde `200` y que los datos llegan bien.
