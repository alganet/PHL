--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A union parameter whose string member's __toString() throws raises that exception
--FILE--
<?php
class Refuses {
    public function __toString(): string { throw new Exception('no string'); }
}
function takes(string|int $value) { echo "body ran\n"; }
function takesNullable(string|int|null $value) { echo "body ran\n"; }

foreach (['takes', 'takesNullable'] as $f) {
    try {
        $f(new Refuses);
    } catch (Throwable $e) {
        echo $f, ': ', get_class($e), ': ', $e->getMessage(), ' previous: ',
            $e->getPrevious() ? get_class($e->getPrevious()) : 'none', "\n";
    }
}
echo "done\n";
?>
--EXPECT--
takes: Exception: no string previous: none
takesNullable: Exception: no string previous: none
done
