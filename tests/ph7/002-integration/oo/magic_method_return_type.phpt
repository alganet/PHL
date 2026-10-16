--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A magic method's declared return type must fit the one php fixes for it
--DESCRIPTION--
php fixes the answer of __clone, __unset, __set, __unserialize and __wakeup (void),
__isset (bool), __serialize and __sleep (array), __set_state (object) and
__debugInfo (?array), and refuses a declared return type that does not fit
inside it: "A::__clone(): Return type must be void when declared". `never`
always fits, `true`/`false` are bool, a class type fits only an object. This
engine checked only __toString.
--FILE--
<?php
/* php gives most magic methods a fixed return type, and one DECLARED must fit
 * inside it: `never` always does, `true` and `false` are bool, and a class type
 * only fits where the answer is an object. */
$d = sys_get_temp_dir() . '/phlt-magicrt-' . getmypid();
@mkdir($d);
$cases = [
    '__clone(): int'         => 'public function __clone(): int {}',
    '__isset(): ?bool'       => 'public function __isset($n): ?bool {}',
    '__unset(): int'         => 'public function __unset($n): int {}',
    '__set(): bool'          => 'public function __set($n, $v): bool {}',
    '__serialize(): ?array'  => 'public function __serialize(): ?array {}',
    '__unserialize(): array' => 'public function __unserialize(array $d): array {}',
    '__set_state(): int'     => 'public static function __set_state(array $a): int {}',
    '__debugInfo(): int'     => 'public function __debugInfo(): int {}',
    '__SLEEP(): int'         => 'public function __SLEEP(): int {}',
    '__wakeup(): bool'       => 'public function __wakeup(): bool {}',
    'fitting'                => 'public function __clone(): void {} public function __isset($n): true {}'
                              . ' public static function __set_state(array $a): static { return new static; }'
                              . ' public function __debugInfo(): array { return []; } public function __wakeup(): never { exit; }',
];
foreach ($cases as $name => $member) {
    $f = "$d/case.php";
    file_put_contents($f, "<?php\nclass A { $member }\necho \"ran\\n\";\n");
    $out = shell_exec(escapeshellarg(PHP_BINARY) . ' -d display_errors=1 -d log_errors=0 ' . escapeshellarg($f) . ' 2>&1');
    $out = str_replace([$f, strtr($f, '/', '\\')], 'FILE', (string)$out);
    echo "$name: ", trim(preg_replace('/\s+/', ' ', $out)), "\n";
    unlink($f);
}
rmdir($d);
?>
--EXPECT--
__clone(): int: Fatal error: A::__clone(): Return type must be void when declared in FILE on line 2 Stack trace: #0 {main}
__isset(): ?bool: Fatal error: A::__isset(): Return type must be bool when declared in FILE on line 2 Stack trace: #0 {main}
__unset(): int: Fatal error: A::__unset(): Return type must be void when declared in FILE on line 2 Stack trace: #0 {main}
__set(): bool: Fatal error: A::__set(): Return type must be void when declared in FILE on line 2 Stack trace: #0 {main}
__serialize(): ?array: Fatal error: A::__serialize(): Return type must be array when declared in FILE on line 2 Stack trace: #0 {main}
__unserialize(): array: Fatal error: A::__unserialize(): Return type must be void when declared in FILE on line 2 Stack trace: #0 {main}
__set_state(): int: Fatal error: A::__set_state(): Return type must be object when declared in FILE on line 2 Stack trace: #0 {main}
__debugInfo(): int: Fatal error: A::__debugInfo(): Return type must be ?array when declared in FILE on line 2 Stack trace: #0 {main}
__SLEEP(): int: Fatal error: A::__SLEEP(): Return type must be array when declared in FILE on line 2 Stack trace: #0 {main}
__wakeup(): bool: Fatal error: A::__wakeup(): Return type must be void when declared in FILE on line 2 Stack trace: #0 {main}
fitting: ran
