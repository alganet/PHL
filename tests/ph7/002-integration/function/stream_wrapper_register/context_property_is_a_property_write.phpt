--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
stream_wrapper_register(): $context is set on the wrapper by an ordinary property write, which a declared type or readonly can refuse
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* php puts the stream context (null for an opener that has none, like a stat)
 * on each new wrapper instance the way a script assignment from the calling
 * scope would. A class that declares $context with a type that cannot hold it
 * gets the TypeError, a readonly one the "from global scope" Error, and the
 * operation is abandoned -- with no "Failed to open" warning, since php shows
 * none while an exception is pending. This engine wrote the slot directly. */
class CpwFoo {}
class CpwTyped {
    public CpwFoo $context;
    function dir_opendir($path, $options) { echo "  dir_opendir\n"; return true; }
    function stream_open($path, $mode, $options, &$opened_path) { echo "  stream_open\n"; return true; }
    function url_stat($path, $flags) { echo "  url_stat\n"; return []; }
}
class CpwNullable {
    public ?CpwFoo $context;
    function stream_open($path, $mode, $options, &$opened_path) { echo "  stream_open\n"; return true; }
    function url_stat($path, $flags) { echo "  url_stat\n"; return ['size' => 1]; }
}
class CpwReadonly {
    public readonly mixed $context;
    function stream_open($path, $mode, $options, &$opened_path) { echo "  stream_open\n"; return true; }
}
class CpwUntyped {
    public $context = 'replaced';
    function stream_open($path, $mode, $options, &$opened_path) {
        echo "  stream_open with ", get_debug_type($this->context), "\n";
        return true;
    }
}
stream_wrapper_register('cpwtyped', 'CpwTyped');
stream_wrapper_register('cpwnull', 'CpwNullable');
stream_wrapper_register('cpwro', 'CpwReadonly');
stream_wrapper_register('cpwplain', 'CpwUntyped');
$cpwCalls = [
    'dir() on CpwFoo' => fn() => dir('cpwtyped://'),
    'fopen() on CpwFoo' => fn() => fopen('cpwtyped://', 'r'),
    'file_exists() on CpwFoo' => fn() => file_exists('cpwtyped://'),
    'fopen() on ?CpwFoo' => fn() => fopen('cpwnull://', 'r'),
    'file_exists() on ?CpwFoo' => fn() => file_exists('cpwnull://'),
    'fopen() on readonly' => fn() => fopen('cpwro://', 'r'),
    'fopen() on untyped' => fn() => fopen('cpwplain://', 'r'),
];
foreach ($cpwCalls as $cpwLabel => $cpwCall) {
    echo "$cpwLabel\n";
    try {
        echo "  ", get_debug_type($cpwCall()), "\n";
    } catch (Throwable $cpwErr) {
        echo "  ", get_class($cpwErr), ': ', $cpwErr->getMessage(), "\n";
    }
}
?>
--EXPECT--
dir() on CpwFoo
    TypeError: Cannot assign resource to property CpwTyped::$context of type CpwFoo
fopen() on CpwFoo
    TypeError: Cannot assign resource to property CpwTyped::$context of type CpwFoo
file_exists() on CpwFoo
    TypeError: Cannot assign null to property CpwTyped::$context of type CpwFoo
fopen() on ?CpwFoo
    TypeError: Cannot assign resource to property CpwNullable::$context of type ?CpwFoo
file_exists() on ?CpwFoo
    url_stat
bool
fopen() on readonly
    Error: Cannot modify protected(set) readonly property CpwReadonly::$context from global scope
fopen() on untyped
    stream_open with resource (stream-context)
resource (stream)
