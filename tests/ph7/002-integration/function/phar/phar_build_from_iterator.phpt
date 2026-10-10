--TEST--
PharData::buildFromIterator() copies the files a walk names
--INI--
phar.readonly=0
--FILE--
<?php
/* buildFromIterator() without a base directory: each element is a file to
 * copy in, its KEY names the entry, and the answer maps every entry to the
 * path opened. A refusal part-way keeps what was copied in the object, and
 * the archive is written once, after the walk. */
$dir = sys_get_temp_dir() . '/phl_phar_bfi_' . getmypid();
@mkdir($dir);
$real = realpath($dir);
$show = function ($s) use ($real, $dir) {
    return str_replace([strtr($real, '\\', '/'), strtr($dir, '\\', '/')], '<dir>',
        strtr((string)$s, '\\', '/'));
};
file_put_contents("$dir/a.txt", "A");
file_put_contents("$dir/b.txt", "BB");
$n = 0;
$run = function ($label, $fn) use ($dir, $show, &$n) {
    echo "-- $label\n";
    $file = "$dir/o" . (++$n) . ".tar";
    $p = new PharData($file);
    try {
        $r = $fn($p);
        ksort($r);
        foreach ($r as $k => $v) {
            echo "  ", var_export($k, true), " => ", $show($v), "\n";
        }
    } catch (Throwable $e) {
        echo "  ", get_class($e), ": ", $show($e->getMessage()), "\n";
    }
    echo "  count ", count($p), ", on disk ", var_export(file_exists($file), true), "\n";
    unset($p);
    if (file_exists($file)) {
        $q = new PharData($file);
        foreach ($q as $f) {
            echo "  ", $f->getFilename(), " = ", var_export(file_get_contents("phar://$file/" . $f->getFilename()), true), "\n";
        }
    }
};
$run('string values', fn($p) => $p->buildFromIterator(new ArrayIterator(['x' => "$dir/a.txt", 'y' => "$dir/b.txt"])));
$run('a relative value', function ($p) use ($dir) {
    chdir($dir);
    return $p->buildFromIterator(new ArrayIterator(['rel' => 'a.txt']));
});
$run('an open stream', fn($p) => $p->buildFromIterator(new ArrayIterator(['s' => fopen("$dir/b.txt", 'r')])));
$run('a stream part-read', function ($p) use ($dir) {
    $h = fopen("$dir/b.txt", 'r');
    fread($h, 1);
    return $p->buildFromIterator(new ArrayIterator(['s' => $h]));
});
$run('the magic .phar directory', fn($p) => $p->buildFromIterator(new ArrayIterator(['.phar/x' => "$dir/a.txt", '/.phar' => "$dir/a.txt", '.pharx' => "$dir/a.txt"])));
$run('a generator', fn($p) => $p->buildFromIterator((function () use ($dir) { yield 'g' => "$dir/a.txt"; })()));
$run('an aggregate', fn($p) => $p->buildFromIterator(new ArrayObject(['agg' => "$dir/b.txt"])));
$run('nothing to add', fn($p) => $p->buildFromIterator(new ArrayIterator([])));
$run('null base', fn($p) => $p->buildFromIterator(new ArrayIterator(['n' => "$dir/a.txt"]), null));
$run('empty base', fn($p) => $p->buildFromIterator(new ArrayIterator(['e' => "$dir/a.txt"]), ''));

echo "== refusals\n";
class MyIt extends ArrayIterator {}
$run('an int key', fn($p) => $p->buildFromIterator(new ArrayIterator(["$dir/a.txt"])));
$run('an int value', fn($p) => $p->buildFromIterator(new MyIt(['k' => 5])));
$run('an object value', fn($p) => $p->buildFromIterator(new ArrayIterator(['k' => new stdClass])));
$run('a stream under an int key', fn($p) => $p->buildFromIterator(new ArrayIterator([fopen("$dir/a.txt", 'r')])));
$run('a closed stream', function ($p) use ($dir) {
    $h = fopen("$dir/a.txt", 'r');
    fclose($h);
    return $p->buildFromIterator(new ArrayIterator(['c' => $h]));
});
$run('an SplFileInfo without a base', fn($p) => $p->buildFromIterator(new ArrayIterator(['i' => new SplFileInfo("$dir/a.txt")])));
$run('a missing file', fn($p) => $p->buildFromIterator(new ArrayIterator(['m' => "$dir/nope"])));
$run('after one good entry', fn($p) => $p->buildFromIterator(new ArrayIterator(['ok' => "$dir/a.txt", 'bad' => 1])));
$run('a throwing iterator', fn($p) => $p->buildFromIterator((function () use ($dir) { yield 'g' => "$dir/a.txt"; throw new LogicException('boom'); })()));
$run('not Traversable', fn($p) => $p->buildFromIterator(new stdClass));
$run('no argument', fn($p) => $p->buildFromIterator());

echo "== a Phar under phar.readonly\n";
$p = new Phar("$dir/x.phar");
$p->addFromString('keep', 'K');
unset($p);
ini_set('phar.readonly', '1');
$p = new Phar("$dir/x.phar");
foreach ([fn() => $p->buildFromIterator(new ArrayIterator(['z' => "$dir/a.txt"])),
          fn() => $p->buildFromDirectory($dir)] as $fn) {
    try {
        $fn();
    } catch (Throwable $e) {
        echo get_class($e), ": ", $e->getMessage(), "\n";
    }
}
echo count($p), "\n";
unset($p);
chdir(sys_get_temp_dir());
foreach (glob("$dir/*") as $f) {
    unlink($f);
}
rmdir($dir);
?>
--EXPECT--
-- string values
  'x' => <dir>/a.txt
  'y' => <dir>/b.txt
  count 2, on disk true
  x = 'A'
  y = 'BB'
-- a relative value
  'rel' => <dir>/a.txt
  count 1, on disk true
  rel = 'A'
-- an open stream
  's' => [stream]
  count 1, on disk true
  s = 'BB'
-- a stream part-read
  's' => [stream]
  count 1, on disk true
  s = 'B'
-- the magic .phar directory
  '.pharx' => <dir>/a.txt
  count 1, on disk true
  .pharx = 'A'
-- a generator
  'g' => <dir>/a.txt
  count 1, on disk true
  g = 'A'
-- an aggregate
  'agg' => <dir>/b.txt
  count 1, on disk true
  agg = 'BB'
-- nothing to add
  count 0, on disk false
-- null base
  'n' => <dir>/a.txt
  count 1, on disk true
  n = 'A'
-- empty base
  'e' => <dir>/a.txt
  count 1, on disk true
  e = 'A'
== refusals
-- an int key
  UnexpectedValueException: Iterator ArrayIterator returned an invalid key (must return a string)
  count 0, on disk false
-- an int value
  UnexpectedValueException: Iterator MyIt returned an invalid value (must return a string, a stream, or an SplFileInfo object)
  count 0, on disk false
-- an object value
  UnexpectedValueException: Iterator ArrayIterator returned an invalid value (must return a string, a stream, or an SplFileInfo object)
  count 0, on disk false
-- a stream under an int key
  UnexpectedValueException: Iterator ArrayIterator returned an invalid key (must return a string)
  count 0, on disk false
-- a closed stream
  BadMethodCallException: Iterator ArrayIterator returned an invalid stream handle
  count 0, on disk false
-- an SplFileInfo without a base
  BadMethodCallException: Iterator ArrayIterator returns an SplFileInfo object, so base directory must be specified
  count 0, on disk false
-- a missing file
  UnexpectedValueException: Iterator ArrayIterator returned a file that could not be opened "<dir>/nope"
  count 0, on disk false
-- after one good entry
  UnexpectedValueException: Iterator ArrayIterator returned an invalid value (must return a string, a stream, or an SplFileInfo object)
  count 1, on disk false
-- a throwing iterator
  LogicException: boom
  count 1, on disk false
-- not Traversable
  TypeError: PharData::buildFromIterator(): Argument #1 ($iterator) must be of type Traversable, stdClass given
  count 0, on disk false
-- no argument
  ArgumentCountError: PharData::buildFromIterator() expects at least 1 argument, 0 given
  count 0, on disk false
== a Phar under phar.readonly
UnexpectedValueException: Cannot write out phar archive, phar is read-only
UnexpectedValueException: Cannot write to archive - write operations restricted by INI setting
1
