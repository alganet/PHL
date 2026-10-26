--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An enum's backing type is read as a whole type before it is refused
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-enum-backing-' . getmypid();
@mkdir($dir);

$cases = [
    'enum Suit : self {}',
    'namespace N; enum Suit : Self {}',
    'enum Suit : static {}',
    'enum Suit : parent {}',
    'enum Suit : ?int {}',
    'enum Suit : int|string {}',
    'enum Suit : iterable {}',
    'enum Suit : int| {}',
    'enum Suit : int|? {}',
    'enum Suit : string implements JsonSerializable { case A = "a"; public function jsonSerialize(): mixed { return 1; } }',
];

$n = 0;
foreach ($cases as $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $src . "\n");
    $out = [];
    $rc = 0;
    exec(escapeshellarg(PHP_BINARY) . ' -l ' . escapeshellarg($file) . ' 2>&1', $out, $rc);
    $verdict = 'accepted';
    if (preg_match('/(?:Fatal|Parse) error: +(.*) in .* on line (\d+)/', implode("\n", $out), $m)) {
        $verdict = $m[1] . ' (line ' . $m[2] . ')';
    }
    echo $src, "\n    ", $verdict, "\n";
    @unlink($file);
}
@rmdir($dir);
--EXPECT--
enum Suit : self {}
    Enum backing type must be int or string, Suit given (line 2)
namespace N; enum Suit : Self {}
    Enum backing type must be int or string, N\Suit given (line 2)
enum Suit : static {}
    Enum backing type must be int or string, static given (line 2)
enum Suit : parent {}
    Cannot use "parent" when current class scope has no parent (line 2)
enum Suit : ?int {}
    Enum backing type must be int or string, ?int given (line 2)
enum Suit : int|string {}
    Enum backing type must be int or string, string|int given (line 2)
enum Suit : iterable {}
    Enum backing type must be int or string, Traversable|array given (line 2)
enum Suit : int| {}
    syntax error, unexpected token "{" (line 2)
enum Suit : int|? {}
    syntax error, unexpected token "?" (line 2)
enum Suit : string implements JsonSerializable { case A = "a"; public function jsonSerialize(): mixed { return 1; } }
    accepted
