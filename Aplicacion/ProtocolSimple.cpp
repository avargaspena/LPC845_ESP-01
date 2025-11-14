// ProtocolSimple.cpp
#include "ProtocolSimple.h"

// Si tu driver serialCom tiene una función global de escribir -> úsala aquí.
// A modo de ejemplo, llamo a una función externa UART_Write(const char*).
// Reemplaza uartWrite() por la función real que tengas.
extern void UART_Write(const char *s); // si existe en tu proyecto

ProtocolSimple::ProtocolSimple()
: state(WAIT_START), idx(0)
{
    memset(buffer,0,sizeof(buffer));
}

void ProtocolSimple::receiveByte(char c)
{
    switch(state)
    {
        case WAIT_START:
            if (c == '$') {
                idx = 0;
                memset(buffer, 0, sizeof(buffer));
                state = READ_PAYLOAD;
            }
            break;

        case READ_PAYLOAD:
            if (c == '#') {
                buffer[idx] = '\0';
                handleFrame(buffer);
                state = WAIT_START;
            } else {
                if (idx < PROTO_PAYLOAD_MAX - 1) {
                    buffer[idx++] = c;
                } else {
                    // overflow: reset
                    state = WAIT_START;
                    idx = 0;
                }
            }
            break;
    }
}

void ProtocolSimple::handleFrame(const char* payload)
{
    // payload expected: "PxxxOxxx" (digits)
    int P=0, O=0;
    // toleramos formatos un poco distintos: usamos sscanf
    int res = sscanf(payload, "P%dO%d", &P, &O);
    if (res >= 1) {
        // llamar callback débilmente acoplado
        onFrameDecoded(P, O);
    }
}

void ProtocolSimple::process()
{
    // si necesitás timeout para frames incompletos, lo podés manejar acá
}

static void intTo3(int v, char *out) {
    // convierte 0..999 a "xxx" con ceros a la izquierda
    if (v < 0) v = 0;
    if (v > 999) v = 999;
    out[0] = '0' + (v/100)%10;
    out[1] = '0' + (v/10)%10;
    out[2] = '0' + (v%10);
}

void ProtocolSimple::sendFrame(int P, int O)
{
    char msg[16];
    char a[4]; a[3]=0;
    char b[4]; b[3]=0;
    intTo3(P, a);
    intTo3(O, b);
    snprintf(msg, sizeof(msg), "$P%sO%s#", a, b);
    uartWrite(msg);
}

void ProtocolSimple::uartWrite(const char* s)
{
    // Adaptá esta función a tu driver real
    #ifdef UART_Write
      UART_Write(s);
    #else
      // Si no existe UART_Write, implementá usando serialCom o la API que tengas.
      // Ejemplo (hipotético): serialCom::getInstance(0)->Transmitir((uint8_t*)s, strlen(s));
    #endif
}

// Default weak callback — sobrescribilo desde main si querés otro comportamiento
void ProtocolSimple::onFrameDecoded(int P, int O)
{
    // Por defecto, solo un ejemplo: podrías encender led o guardar valores
    (void)P; (void)O;
}

