--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
registerPhpFunctions() screens the name each callable is registered under
--EXTENSIONS--
dom
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Shout { static function loud($s) { return strtoupper($s); } }
class Hook { function __invoke() {} }
class Alias { function __invoke() {} function __toString(): string { return 'strrev'; } }

$doc = new DOMDocument();
$doc->loadXML('<note/>');
$cases = [
    'array callable' => [[Shout::class, 'loud']],
    'closure' => [fn() => 1],
    'invokable' => [new Hook],
    'stringable invokable' => [new Alias],
    'empty key' => ['' => 'strlen'],
    'nul key' => ["k\0" => 'strlen'],
    'int key' => [7 => 'strlen'],
    'bad callable, bad key' => ['' => 'no_such_fn'],
    'empty string' => '',
    'nul string' => "no_such\0fn",
];
foreach ($cases as $label => $restrict) {
    $xp = new DOMXPath($doc);
    $xp->registerNamespace('php', 'http://php.net/xpath');
    echo "$label: ";
    try {
        $xp->registerPhpFunctions($restrict);
        echo "registered\n";
    } catch (Throwable $e) {
        echo get_class($e), ': ', $e->getMessage(), "\n";
        continue;
    }
    foreach (['Array', 'strrev', 'strlen'] as $fn) {
        try {
            echo "  $fn => ", var_export($xp->evaluate("php:function('$fn', 'ab')"), true), "\n";
        } catch (Error $e) {
            echo "  $fn => ", $e->getMessage(), "\n";
        }
    }
}
?>
--EXPECTF--
array callable: 
Warning: Array to string conversion in %s on line 25
registered
  Array => 'AB'
  strrev =>   strrev => No callback handler "strrev" registered
  strlen =>   strlen => No callback handler "strlen" registered
closure: Error: Object of class Closure could not be converted to string
invokable: Error: Object of class Hook could not be converted to string
stringable invokable: registered
  Array =>   Array => No callback handler "Array" registered
  strrev => ''
  strlen =>   strlen => No callback handler "strlen" registered
empty key: ValueError: DOMXPath::registerPhpFunctions(): Argument #1 ($restrict) must be an array containing valid callback names
nul key: ValueError: DOMXPath::registerPhpFunctions(): Argument #1 ($restrict) must be an array containing valid callback names
int key: registered
  Array =>   Array => No callback handler "Array" registered
  strrev =>   strrev => No callback handler "strrev" registered
  strlen => '2'
bad callable, bad key: TypeError: DOMXPath::registerPhpFunctions(): Argument #1 ($restrict) must be an array with valid callbacks as values, function "no_such_fn" not found or invalid function name
empty string: ValueError: DOMXPath::registerPhpFunctions(): Argument #1 ($restrict) must be a valid callback name
nul string: ValueError: DOMXPath::registerPhpFunctions(): Argument #1 ($restrict) must be a valid callback name
