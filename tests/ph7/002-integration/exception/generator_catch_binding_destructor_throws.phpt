--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A destructor throwing as a generator's catch binds its variable leaves the generator
--FILE--
<?php
class Noisy {
    public function __construct(private string $name) {}
    public function __destruct() {
        throw new RuntimeException("{$this->name} gone");
    }
}

function steps() {
    $e = new Noisy('held');
    yield 'before';
    try {
        throw new LogicException('inner');
    } catch (LogicException $e) {
        echo "unreachable\n";
    } finally {
        echo "generator finally\n";
    }
    yield 'after';
}

$gen = steps();
try {
    foreach ($gen as $step) {
        echo "step: $step\n";
    }
} catch (RuntimeException $x) {
    echo 'caught: ', $x->getMessage(), ' previous: ', get_class($x->getPrevious() ?? $x), "\n";
}
var_dump($gen->valid());

function again() {
    for ($i = 0; $i < 3; $i++) {
        $e = new Noisy("round $i");
        try {
            throw new LogicException("throw $i");
        } catch (LogicException $e) {
            echo "unreachable\n";
        }
        yield $i;
    }
}
try {
    foreach (again() as $v) { echo "got $v\n"; }
} catch (RuntimeException $x) {
    echo 'caught: ', $x->getMessage(), "\n";
}
echo "done\n";
?>
--EXPECT--
step: before
generator finally
caught: held gone previous: RuntimeException
bool(false)
caught: round 0 gone
done
