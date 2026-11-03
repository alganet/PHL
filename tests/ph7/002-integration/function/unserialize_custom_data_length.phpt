--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unserialize() of a C: payload: its data length is read signed, and a negative or overflowing one is "Insufficient data"
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* php's object_custom() reads the data length with its signed reader -- an
 * overflow warns "Numerical result out of range" and saturates to
 * PHP_INT_MAX -- then wants `:{`, and refuses a negative length or one that
 * does not fit before the end with "Insufficient data for unserializing - N
 * required, M present", blamed past the '{'. This engine's unsigned reader
 * gave up at the sign or mid-digits, blaming the wrong offset in silence. */
class UcdPayload implements Serializable {
    public function serialize() { return ''; }
    public function unserialize($data) { echo "  unserialize(", var_export($data, true), ")\n"; }
    public function __serialize(): array { return []; }
    public function __unserialize(array $data): void {}
}
$ucdPayloads = [
    'C:10:"UcdPayload":18446744075857035259:{}',
    'C:10:"UcdPayload":-1:{}',
    'C:10:"UcdPayload":5:{}',
    'C:10:"UcdPayload":2:xab}',
    'C:10:"UcdPayload":2:{abc}',
    'C:10:"UcdPayload":2:{ab}',
];
foreach ($ucdPayloads as $ucdPayload) {
    echo json_encode($ucdPayload), "\n";
    var_dump(is_object(unserialize($ucdPayload)));
}
?>
--EXPECTF--
"C:10:\"UcdPayload\":18446744075857035259:{}"

Warning: unserialize(): Numerical result out of range in %s on line 24

Warning: Insufficient data for unserializing - 9223372036854775807 required, 1 present in %s on line 24

Warning: unserialize(): Error at offset 40 of 41 bytes in %s on line 24
bool(false)
"C:10:\"UcdPayload\":-1:{}"

Warning: Insufficient data for unserializing - -1 required, 1 present in %s on line 24

Warning: unserialize(): Error at offset 22 of 23 bytes in %s on line 24
bool(false)
"C:10:\"UcdPayload\":5:{}"

Warning: Insufficient data for unserializing - 5 required, 1 present in %s on line 24

Warning: unserialize(): Error at offset 21 of 22 bytes in %s on line 24
bool(false)
"C:10:\"UcdPayload\":2:xab}"

Warning: unserialize(): Error at offset 20 of 24 bytes in %s on line 24
bool(false)
"C:10:\"UcdPayload\":2:{abc}"

Warning: unserialize(): Error at offset 23 of 25 bytes in %s on line 24
bool(false)
"C:10:\"UcdPayload\":2:{ab}"
  unserialize('ab')
bool(true)
