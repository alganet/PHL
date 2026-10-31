--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An internal frame lists the named extras its variadic took
--INI--
zend.exception_ignore_args=0
--FILE--
<?php
function frames(Throwable $e) {
    foreach ($e->getTrace() as $f) {
        $out = [];
        foreach ($f['args'] ?? [] as $k => $a) {
            $out[] = (is_string($k) ? "$k: " : '') . (is_object($a) ? get_class($a) : var_export($a, true));
        }
        echo '  ', isset($f['class']) ? $f['class'] . $f['type'] : '',
            preg_replace('/\{closure:.*\}/', '{closure}', $f['function']), '(', implode(', ', $out), ")\n";
    }
}
$cases = [
    fn() => (new Fiber(function (int $a, $b = 2, int $c = 0) {}))->start(c: "x", a: 1),
    fn() => (new Fiber(function (...$r) { throw new Exception; }))->start(1, k: 2),
    fn() => call_user_func(function (int $x) {}, x: "q"),
    fn() => sprintf("%s", 1, x: 2),
];
foreach ($cases as $c) {
    try { $c(); } catch (Throwable $e) { echo get_class($e), "\n"; frames($e); }
}
--EXPECT--
TypeError
  {closure}(1, 2, 'x')
  Fiber->start(c: 'x', a: 1)
  {closure}()
Exception
  {closure}(1, k: 2)
  Fiber->start(1, k: 2)
  {closure}()
TypeError
  {closure}('q')
  call_user_func(Closure, x: 'q')
  {closure}()
ArgumentCountError
  sprintf('%s', 1, x: 2)
  {closure}()
