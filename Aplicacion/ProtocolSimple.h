// ProtocolSimple.h
#ifndef PROTOCOLSIMPLE_H_
#define PROTOCOLSIMPLE_H_

#include <stdint.h>
#include <stdio.h>
#include <string.h>

// Tamaño máximo del payload entre '$' y '#'
#define PROTO_PAYLOAD_MAX 32

class ProtocolSimple {
public:
    ProtocolSimple();
    // Llamar por cada byte recibido por UART (desde IRQ o driver)
    void receiveByte(char c);

    // Llamar periódicamente si querés procesar timeouts (implementación vacía por ahora)
    void process();

    // Enviar frame con 2 valores (se ajusta a 3 dígitos con ceros a la izquierda)
    void sendFrame(int P, int O);

    // Callback de aplicación: reemplazá por la acción que quieras (guardar, actualizar variable, etc.)
    // Podés enlazar esta función en tu main o clase.
    void onFrameDecoded(int P, int O);

private:
    enum State { WAIT_START, READ_PAYLOAD } state;
    char buffer[PROTO_PAYLOAD_MAX];
    uint8_t idx;

    void handleFrame(const char* payload); // payload sin $ y sin #
    void uartWrite(const char* s); // wrapper al driver UART (define segun tu driver)
};

#endif // PROTOCOLSIMPLE_H_
