# Imágenes para los dashboards

**Aprobadas por el autor el 27/12/2026: van en el paquete de la 6.0.** Para verlas todas juntas: `docs\duet\extra\x11b_vista\antes_y_despues.png`.

## Cómo se ponen

```
python scripts/activate_dash_art.py
```

Cambia 25 archivos y guarda los de antes en `aurora_assets\anteriores_v5`. No hace ningún commit. Después hay que compilar el Manager, porque lleva el icono dentro, y regenerar el paquete.

- Volver a las de antes: `python scripts/activate_dash_art.py --undo`
- Ver cuáles están puestas: `python scripts/activate_dash_art.py --status`

Si algún archivo no coincide con `SHA256SUMS.txt`, el comando no cambia nada.

## Qué hay

| Archivo | Medida | Dónde se ve |
|---|---|---|
| `GCFFFF3601.asset` | 900×600 | Carátula en Aurora y Freestyle; Omni 360 y Series 360 la importan de Aurora |
| `BKFFFF3601.asset` | 1280×720 | Fondo en Aurora y Freestyle |
| `GLFFFF3601.asset` | icono 128×128, banner 420×95 | Listas de Aurora y Freestyle |
| `SSFFFF3601.asset` | cuatro de 1000×562 | Capturas en la ficha de Aurora. Hoy no hay |
| `nxeart` | banner, fondo, portada, carátula, ranura e icono | Junto al Manager, para dashboards que usan imágenes del panel original |
| `manager_icon.png` | 64×64 | Icono del Manager |
| `omni360\` | cubierta 418×512, fondo 1280×720, icono 512×512 | Solo para pedir entrar en la tienda de Omni 360 |
| Resto de PNG | varias | Los mismos dibujos, para la web y el repositorio |

Las capturas son pantallas reales del Manager pintadas en el PC con datos de ejemplo. Si en la consola ya hay capturas que no puso AnyLink, se respetan.

## Volver a dibujarlas

`python scripts/gen_dash_art.py` escribe esta carpeta entera a partir del código; los SVG quedan en `src\`. Para rehacer también las capturas, primero `tests\host\dash_captures.cmd` y luego `--captures CARPETA`.
