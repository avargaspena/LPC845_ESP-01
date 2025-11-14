// main.cpp  (Proyecto_LPC/Aplicacion)
#include "Init.h"       // tu inicializador existente (deja como está)
#include "serialCom.h"  // driver UART existente (se usa tal cual)
#include "ProtocolSimple.h"

#include "ESP001.h"     // Si ya existe, lo usamos solo como "passthrough" (ver ESP001.h/cpp)

ProtocolSimple protocol;

int main()
{
    Inicializar(); // función que ya tenés en Init.cpp (o adaptá si se llama distinto)

    // Inicializar UART usado para comunicacion con ESP-01
    // Asumimos que tu driver serialCom ya crea y configura la UART en Init o aquí.
    // Si tu driver necesita parámetros, configuralos antes.

    // Instalar callback de recepción UART (si tu driver lo soporta)
    // Aquí se registra una función que será llamada desde la IRQ/handler de serialCom
    serialCom *uart = serialCom::getInstance(0); // ejemplo: UART0
    if (uart) {
        uart->setRxCallback([](uint8_t b){
            // Pasar cada byte al parser
            protocol.receiveByte((char)b);
        });
    }

    // Si preferís que la UART invoque handlerIRQ y luego se llame a serialCom.processRx(),
    // adaptá la lambda a tu API. La idea es: cada byte recibido va a ProtocolSimple::receiveByte

    // Ejemplo: transmisión periódica simulada en loop principal
    uint32_t tick = 0;
    while (1)
    {
        // Si tenés SysTick con 1ms, podes usar un contador global; aquí ejemplifico simple:
        if (tick++ % 1000 == 0) {
            // generar valores de prueba cada 1000 ciclos (ajustá a tu tick real)
            int P = 12;  // leélo de sensores reales
            int O = 105; // idem
            protocol.sendFrame(P, O);
        }

        // Llamar handlers no-bloqueantes si los tenés:
        if (uart) uart->process(); // si tu driver tiene función de 'process'
        protocol.process(); // handler del protocolo (si necesitás temporización)
    }

    return 0;
}


