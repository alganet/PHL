--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A constant expression's trace frame is left out when it names the throw's own line
--FILE--
<?php
function frames(Throwable $e) {
    $out = [];
    foreach ($e->getTrace() as $f) {
        $out[] = $f['function'] . '@' . (($f['file'] ?? '') === __FILE__ ? 'here' : 'other') . ':' . ($f['line'] ?? '-');
    }
    echo $e->getLine(), ' [', implode(' < ', $out), "]\n";
}

class SameLine { const K = 1 + UNDEF_ONE; } try { SameLine::K; } catch (Error $e) { frames($e); }

class NextLine { const K = 1 + UNDEF_TWO; }
try { NextLine::K; } catch (Error $e) { frames($e); }

class Spread { public static $s = [
    UNDEF_THREE]; } try { Spread::$s; } catch (Error $e) { frames($e); }

class Inside { const K = [UNDEF_FOUR]; } function inside() { return Inside::K; } try { inside(); } catch (Error $e) { frames($e); }

class ByName { const K = 1 + UNDEF_FIVE; } try { constant('ByName::K'); } catch (Error $e) { frames($e); }

$file = sys_get_temp_dir() . '/phl-cx-same-line-' . getmypid() . '.php';
file_put_contents($file, "<?php\nclass Elsewhere { const K = 1 + UNDEF_SIX; }\n");
require $file;
unlink($file);
try { Elsewhere::K; } catch (Error $e) { frames($e); }
?>
--EXPECT--
10 []
12 [[constant expression]@here:13]
16 []
18 [inside@here:18]
20 [constant@here:20]
2 [[constant expression]@here:26]
