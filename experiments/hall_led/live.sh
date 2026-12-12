#!/bin/bash
# Prints the live values of the 3 sensors from the running board.
# Stop with Ctrl+C. Needs the ST-LINK cable and a flashed hall_led.elf.
cd "$(dirname "$0")"

addr() { arm-none-eabi-nm hall_led.elf | awk -v n="$1" '$3 == n {print "0x" $1}'; }
ZERO=$(addr g_zero); MV=$(addr g_mv); DUTY=$(addr g_duty)

while true; do
    v=($(openocd -f board/stm32f3discovery.cfg -c init \
           -c "mdw $ZERO 3" -c "mdw $MV 3" -c "mdw $DUTY 3" -c exit 2>&1 \
         | awk '/^0x/ {print "0x" $2, "0x" $3, "0x" $4}'))
    if [ ${#v[@]} -eq 9 ]; then
        for i in 0 1 2; do
            printf "S%d: %4d mV (zero %4d) duty %4d | " $((i+1)) "${v[$((3+i))]}" "${v[$i]}" "${v[$((6+i))]}"
        done
        echo
    else
        echo "no data (is the ST-LINK cable plugged in?)"
        sleep 1
    fi
done
