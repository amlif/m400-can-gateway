#!/bin/sh
# Test des Fahrtenbuchs (rides.h) am PC, ohne ESP. Braucht g++ (C++17).
# Jeder Programmlauf entspricht einem Start des Gateways; Flash und Einstellungen liegen in
# Dateien in einem frischen Ordner unter /tmp.
# 128 KB = altes Gerät mit Standard-Aufteilung, 512 KB = 4-MB-Board, 8064 KB = 16-MB-Board.
set -e
cd "$(dirname "$0")"
for kb in 128 512 8064; do g++ -std=gnu++17 -O1 -DFLASHKB=$kb -Istub -include cstdarg test.cpp -o /tmp/ridetest$kb; done
t() { b=$1; d=$(mktemp -d); shift; (cd "$d" && for s in "$@"; do /tmp/ridetest$b "$s"; done); echo; }
echo "== 4 MB: Fahrt, Rad schaltet ab";                    t 512 ride10 boot
echo "== 4 MB: Strom weg mitten in der Fahrt";             t 512 cut boot
echo "== 4 MB: Original und Schnell gemischt";             t 512 fast boot
echo "== 4 MB: Schreibtisch, Motor aus";                   t 512 desk
echo "== 4 MB: nur rangieren, keine Fahrt";                t 512 short boot
echo "== 4 MB: echte Stunde, jeder Messpunkt geprüft";     t 512 real
echo "== 4 MB: 16 Stunden-Fahrten, Ring läuft über";       t 512 reallong reallong reallong reallong reallong reallong reallong reallong reallong reallong reallong reallong reallong reallong reallong reallong boot
echo "== alte Aufteilung (128 KB): echte Stunde geprüft";  t 128 real
echo "== alte Aufteilung: 7 lange Fahrten";                t 128 long long long long long long long boot
echo "== 16 MB (8 MB): echte Stunde geprüft";              t 8064 real
echo "== 16 MB: 7 lange Fahrten";                          t 8064 long long long long long long long boot
echo "== zu Hause angekommen, Rad noch an";                 t 512 home one
echo "== zu Hause, danach zweite Fahrt";                   t 512 homeagain boot
echo "== langer Halt unterwegs";                           t 512 away one
