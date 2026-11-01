--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An autoloader throwing while a callback is screened is the refusal, or the previous of call_user_func's
--FILE--
<?php
spl_autoload_register(function ($class) {
    echo "autoload $class\n";
    throw new RuntimeException("cannot load $class");
});
function report(Throwable $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
    if ($prev = $e->getPrevious()) {
        echo "  previous ", get_class($prev), ": ", $prev->getMessage(), "\n";
    }
}
try { array_map('Missing::run', [1]); echo "not reached\n"; } catch (Throwable $e) { report($e); }
try { array_filter([1], ['Absent', 'run']); echo "not reached\n"; } catch (Throwable $e) { report($e); }
try { is_callable('Gone::run'); echo "not reached\n"; } catch (Throwable $e) { report($e); }
try { \call_user_func('Lost::run'); echo "not reached\n"; } catch (Throwable $e) { report($e); }
try { \call_user_func_array('Lost::run', []); echo "not reached\n"; } catch (Throwable $e) { report($e); }
$forward = 'call_user_func';
try { $forward('Lost::run'); echo "not reached\n"; } catch (Throwable $e) { report($e); }
echo "done\n";
--EXPECT--
autoload Missing
RuntimeException: cannot load Missing
autoload Absent
RuntimeException: cannot load Absent
autoload Gone
RuntimeException: cannot load Gone
autoload Lost
TypeError: call_user_func(): Argument #1 ($callback) must be a valid callback, class "Lost" not found
  previous RuntimeException: cannot load Lost
autoload Lost
TypeError: call_user_func_array(): Argument #1 ($callback) must be a valid callback, class "Lost" not found
  previous RuntimeException: cannot load Lost
autoload Lost
RuntimeException: cannot load Lost
done
