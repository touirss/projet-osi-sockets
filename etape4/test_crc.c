#include <stdio.h>
#include "couches.h"

int main(void) {
    uint8_t d[1] = { 0x48 };                 /* 'H' = 01001000 */
    uint8_t crc = calcul_CRC(d, 1);
    printf("CRC de 0x48 = 0x%02X\n", crc);
    printf("Verification sans erreur : %s\n", verifier_CRC(d, 1, crc) ? "OK" : "ERREUR");

    d[0] ^= 0x04;                            /* inverse un bit */
    printf("Verification avec erreur : %s\n", verifier_CRC(d, 1, crc) ? "OK" : "ERREUR");
    return 0;
}