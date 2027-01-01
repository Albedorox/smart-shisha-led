#!/bin/bash
# Gerber, Bohrdaten und PDFs aus KiCad. Aufruf: export.sh <pcb/v1-Ordner>   (KICAD_CLI bei Bedarf setzen)
set -e
V=$1; K=$V/kicad; F=$V/fertigung; CLI=${KICAD_CLI:-kicad-cli}; HOST=${HOST_V1:-$V}
LAY=F.Cu,In1.Cu,In2.Cu,B.Cu,F.Mask,B.Mask,F.Paste,B.Paste,F.Silkscreen,B.Silkscreen,Edge.Cuts
gerber() {   # Platine, Name
  rm -rf "$HOST/fertigung/tmp_$2"; mkdir -p "$HOST/fertigung/tmp_$2"
  $CLI pcb export gerbers -l $LAY --subtract-soldermask --use-drill-file-origin -o "$F/tmp_$2/" "$1" >/dev/null
  $CLI pcb export drill --format excellon --excellon-separate-th --excellon-oval-format alternate --drill-origin plot -o "$F/tmp_$2/" "$1" >/dev/null
  rm -f "$HOST/fertigung/tmp_$2/"*.gbrjob
  (cd "$HOST/fertigung/tmp_$2" && python3 - "../$2.zip" <<'PY'
import os, sys, zipfile
with zipfile.ZipFile(sys.argv[1], "w", zipfile.ZIP_DEFLATED) as z:
    for n in sorted(os.listdir(".")):
        z.writestr(zipfile.ZipInfo(n, (2027, 1, 1, 0, 0, 0)), open(n, "rb").read(), zipfile.ZIP_DEFLATED)
PY
  )
  rm -rf "$HOST/fertigung/tmp_$2"
}
gerber "$K/ShishaLed_Nutzen.kicad_pcb" JLCPCB_Gerber_Nutzen
gerber "$K/ShishaLed_Mainboard.kicad_pcb" Gerber_Einzelplatine
$CLI sch export pdf -o "$V/Schaltplan.pdf" "$K/ShishaLed_Mainboard.kicad_sch" >/dev/null
$CLI pcb export step -f --no-dnp --subst-models --user-origin 100x100mm -o "$V/ShishaLed_Mainboard.step" "$K/ShishaLed_Mainboard.kicad_pcb" >/dev/null
echo "Export fertig"
