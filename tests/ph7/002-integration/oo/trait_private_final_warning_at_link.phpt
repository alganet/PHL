--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait method an `as final` leaves private and final is warned about where the class links
--DESCRIPTION--
"Private methods cannot be final" for a trait method `as final` makes final
while it stays private is php's one link-time E_COMPILE_WARNING: raised by
the trait binding, so where the class is linked. An anonymous class links at
its first `new` (one nothing reaches never warns, a second `new` does not warn
again), and a class that uses a trait is not bound early, so it warns when its
declaration runs. It stays E_COMPILE_WARNING there: no user handler hears it,
error_get_last() records type 128. Here all three were raised while the file
compiled, before its first statement.
--FILE--
<?php
$code = <<<'CODE'
<?php
trait T { private function m() {} }
set_error_handler(function ($n, $s, $f, $l) { echo "handler: $n $s\n"; return true; });
echo "start\n";
if (false) { $o = new class { use T { m as final; } }; }
function mk() { return new class { use T { m as final; } }; }
echo "before new\n";
$a = mk();
var_dump(error_get_last()['type'] ?? null);
$b = mk();
echo "before class\n";
class N { use T { m as final; } }
echo "end\n";
CODE;
$dir = sys_get_temp_dir() . '/phlt-link-warn-' . getmypid();
@mkdir($dir);
file_put_contents("$dir/t.php", $code);
$out = [];
exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 -d error_reporting=-1 '
    . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
echo str_replace(["$dir/t.php", strtr("$dir/t.php", '/', DIRECTORY_SEPARATOR)], 't.php', trim(implode("\n", $out))), "\n";
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
start
before new

Warning: Private methods cannot be final as they are never overridden by other classes in t.php on line 6
int(128)
before class

Warning: Private methods cannot be final as they are never overridden by other classes in t.php on line 12
end
