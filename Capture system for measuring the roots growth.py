import cv2
import numpy as np
import time
import csv
from datetime import datetime
import os


# --- Configuración inicial ---
CAMERA_INDEX = 1
cam = cv2.VideoCapture(CAMERA_INDEX)
if not cam.isOpened():
    print(f"❌ No se pudo abrir la cámara con índice {CAMERA_INDEX}.")
    exit()

# Crear CSV si no existe
csv_filename = "registro_mediciones.csv"
if not os.path.exists(csv_filename):
    with open(csv_filename, 'w', newline='') as f:
        writer = csv.writer(f)
        writer.writerow(["FechaHora", "Tipo_Luz", "Longitud_cm", "Nombre_Imagen"])

# Tipos de luz disponibles
tipos_luz = [
    "Luz natural", "Roja baja", "Roja alta",
    "Azul baja", "Azul alta", "Verde baja", "Verde alta", "Oscuridad"
]

def seleccionar_tipo_luz():
    print("\n🌈 Tipos de luz disponibles:")
    for i, tipo in enumerate(tipos_luz):
        print(f"{i + 1}. {tipo}")
    while True:
        try:
            opcion = int(input("👉 Ingresa el número del tipo de luz: "))
            if 1 <= opcion <= len(tipos_luz):
                return tipos_luz[opcion - 1]
            else:
                print("⚠ Opción inválida. Intenta de nuevo.")
        except ValueError:
            print("⚠ Ingresa un número válido.")

# Crear estructura de carpetas
def obtener_ruta_guardado(tipo_luz):
    partes = tipo_luz.split()
    if len(partes) == 2:
        color, intensidad = partes
        ruta = os.path.join("fotos", color.capitalize(), intensidad.capitalize())
    else:
        ruta = os.path.join("fotos", tipo_luz.replace(" ", "_").capitalize())
    os.makedirs(ruta, exist_ok=True)
    return ruta

# --- Variables ---
tipo_luz = seleccionar_tipo_luz()
ruta_guardado = obtener_ruta_guardado(tipo_luz)

print("\n📷 Instrucciones:")
print("- ESPACIO: Capturar medición")
print("- ENTER: Cambiar tipo de luz")
print("- ESC: Salir\n")

# --- Bucle principal ---
while True:
    ret, frame = cam.read()
    if not ret:
        print("❌ Error al capturar imagen.")
        break

    cv2.imshow("Presiona ESPACIO para medir", frame)
    key = cv2.waitKey(1)

    if key == 27:  # ESC
        print("👋 Saliendo...")
        break

    elif key == 13:  # ENTER
        tipo_luz = seleccionar_tipo_luz()
        ruta_guardado = obtener_ruta_guardado(tipo_luz)
        print(f"🔄 Cambiado a: {tipo_luz}")

    elif key == 32:  # ESPACIO
        escala_redim = 0.4
        img = cv2.resize(frame, None, fx=escala_redim, fy=escala_redim)

        # Paso 1: Detectar la línea blanca (1 cm)
        gris = cv2.cvtColor(img, cv2.COLOR_BGR2GRAY)
        _, umbral_blanco = cv2.threshold(gris, 200, 255, cv2.THRESH_BINARY)
        contornos_blancos, _ = cv2.findContours(umbral_blanco, cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_SIMPLE)
        contorno_regla = None

        for c in contornos_blancos:
            x, y, w, h = cv2.boundingRect(c)
            if 10 < w < 200 and 2 < h < 30:  # Ajusta estos rangos si es necesario
                contorno_regla = c
                break

        if contorno_regla is None:
            print("⚠ No se detectó la línea blanca de 1 cm.")
            continue

        x, y, w, h = cv2.boundingRect(contorno_regla)
        pixeles_por_cm = w  # línea horizontal de 1 cm

        # Paso 2: Detección del garbanzo
        hsv = cv2.cvtColor(img, cv2.COLOR_BGR2HSV)
        lower = np.array([0, 0, 200])
        upper = np.array([180, 30, 255])
        mask_bg = cv2.inRange(hsv, lower, upper)
        mask_fg = cv2.bitwise_not(mask_bg)

        fg = cv2.bitwise_and(img, img, mask=mask_fg)
        gris_fg = cv2.cvtColor(fg, cv2.COLOR_BGR2GRAY)
        _, umbral = cv2.threshold(gris_fg, 30, 255, cv2.THRESH_BINARY)

        contornos, _ = cv2.findContours(umbral, cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_SIMPLE)
        contornos = sorted(contornos, key=cv2.contourArea, reverse=True)

        if len(contornos) < 2:
            print("⚠ No se encontraron suficientes contornos.")
            continue

        # Filtrar el contorno más grande (la regla)
        garbanzo_contorno = contornos[1]

        # Medir el garbanzo
        rect = cv2.minAreaRect(garbanzo_contorno)
        (center_x, center_y), (width, height), angle = rect
        lado_mayor = max(width, height)
        longitud_cm = lado_mayor / pixeles_por_cm

        # Dibujar resultados
        out = img.copy()
        box = cv2.boxPoints(rect)
        box = np.int0(box)
        cv2.drawContours(out, [box], 0, (0, 255, 0), 2)
        cv2.putText(out, f"{longitud_cm:.2f} cm", (int(center_x), int(center_y)),
                    cv2.FONT_HERSHEY_SIMPLEX, 0.8, (0, 0, 255), 2)

        # Dibujar la línea de referencia
        cv2.rectangle(out, (x, y), (x + w, y + h), (255, 0, 0), 2)
        cv2.putText(out, "1 cm", (x, y - 10),
                    cv2.FONT_HERSHEY_SIMPLEX, 0.5, (255, 0, 0), 1)

        cv2.imshow("Resultado", out)

        # Guardar imagen
        nombre_img = f"medicion_{datetime.now().strftime('%Y%m%d_%H%M%S')}.png"
        ruta_img = os.path.join(ruta_guardado, nombre_img)
        cv2.imwrite(ruta_img, out)
        print(f"✅ Imagen guardada en {ruta_img}")
        print(f"📏 Longitud del garbanzo: {longitud_cm:.2f} cm")

        # Guardar CSV
        with open(csv_filename, 'a', newline='') as f:
            writer = csv.writer(f)
            writer.writerow([datetime.now().isoformat(), tipo_luz, f"{longitud_cm:.2f}", nombre_img])
            print("📝 Medición guardada en CSV")

cam.release()
cv2.destroyAllWindows()
