--TEST--
An archive opened by a relative name is known by its absolute path
--INI--
phar.readonly=0
--FILE--
<?php
/* php expands an archive's name before it opens anything: an existing file
 * is its realpath and a new one its directory's realpath joined to the name.
 * Every url the archive answers is built on that name, and so is the name
 * its entries are recorded under once included. */
$dir = sys_get_temp_dir() . '/phl_phar_relname_' . getmypid();
@mkdir($dir);
@mkdir("$dir/d");
chdir($dir);
$real = strtr(realpath($dir), '\\', '/');
$show = function ($s) use ($real, $dir) {
    return str_replace([$real, strtr($dir, '\\', '/')], '<dir>', (string)$s);
};

echo "-- a new archive\n";
$p = new PharData('d/a.tar');
echo $show($p->getPath()), "\n";
$p->addFromString('x.txt', 'X');
$p->addFromString('sub/y.txt', 'Y');
$p->addFromString('inc.php', '<?php echo "  ", $GLOBALS["show"](__FILE__), " | ", $GLOBALS["show"](__DIR__), "\n";');
unset($p);

echo "-- every spelling is one archive\n";
foreach (['d/a.tar', './d/a.tar', 'd/../d/a.tar', 'd//a.tar', 'd/./a.tar', 'd/a.tar/'] as $n) {
    $q = new PharData($n);
    echo $n, "\n  ", $show($q->getPath()), "\n  ", $show($q->key()), "\n  ",
        $show($q->current()->getPathname()), "\n  ", $show($q['x.txt']->getPathname()), "\n";
}

echo "-- a recursive walk\n";
foreach (new RecursiveIteratorIterator(new PharData('d/a.tar')) as $k => $v) {
    echo '  ', $show($k), ' ', $show($v->getPathname()), ' ', $show($v->getPath()), "\n";
}

echo "-- included through a relative url\n";
include 'phar://d/a.tar/inc.php';
include_once 'phar://./d/a.tar/inc.php';
include_once 'phar://' . $dir . '/d/a.tar/inc.php';
echo file_get_contents('phar://d/a.tar/sub/y.txt'), "\n";

echo "-- refusals\n";
foreach (['nodir/x.tar', 'nodir/x.phar'] as $n) {
    try {
        $n === 'nodir/x.tar' ? new PharData($n) : new Phar($n);
    } catch (Exception $e) {
        echo get_class($e), ': ', $show($e->getMessage()), "\n";
    }
}
file_put_contents('d/bad.tar', str_repeat("\0", 10));
try {
    new PharData('d/bad.tar');
} catch (Exception $e) {
    echo get_class($e), ': ', $show($e->getMessage()), "\n";
}

unset($q);
@unlink("$dir/d/bad.tar");
@unlink("$dir/d/a.tar");
@rmdir("$dir/d");
chdir(sys_get_temp_dir());
@rmdir($dir);
?>
--EXPECT--
-- a new archive
<dir>/d/a.tar
-- every spelling is one archive
d/a.tar
  <dir>/d/a.tar
  phar://<dir>/d/a.tar/inc.php
  phar://<dir>/d/a.tar/inc.php
  phar://<dir>/d/a.tar/x.txt
./d/a.tar
  <dir>/d/a.tar
  phar://<dir>/d/a.tar/inc.php
  phar://<dir>/d/a.tar/inc.php
  phar://<dir>/d/a.tar/x.txt
d/../d/a.tar
  <dir>/d/a.tar
  phar://<dir>/d/a.tar/inc.php
  phar://<dir>/d/a.tar/inc.php
  phar://<dir>/d/a.tar/x.txt
d//a.tar
  <dir>/d/a.tar
  phar://<dir>/d/a.tar/inc.php
  phar://<dir>/d/a.tar/inc.php
  phar://<dir>/d/a.tar/x.txt
d/./a.tar
  <dir>/d/a.tar
  phar://<dir>/d/a.tar/inc.php
  phar://<dir>/d/a.tar/inc.php
  phar://<dir>/d/a.tar/x.txt
d/a.tar/
  <dir>/d/a.tar
  phar://<dir>/d/a.tar/inc.php
  phar://<dir>/d/a.tar/inc.php
  phar://<dir>/d/a.tar/x.txt
-- a recursive walk
  phar://<dir>/d/a.tar/inc.php phar://<dir>/d/a.tar/inc.php phar://<dir>/d/a.tar
  phar://<dir>/d/a.tar/sub/y.txt phar://<dir>/d/a.tar/sub/y.txt phar://<dir>/d/a.tar/sub
  phar://<dir>/d/a.tar/x.txt phar://<dir>/d/a.tar/x.txt phar://<dir>/d/a.tar
-- included through a relative url
  phar://<dir>/d/a.tar/inc.php | phar://<dir>/d/a.tar
Y
-- refusals
UnexpectedValueException: Cannot create phar 'nodir/x.tar', file extension (or combination) not recognised or the directory does not exist
UnexpectedValueException: Cannot create phar 'nodir/x.phar', file extension (or combination) not recognised or the directory does not exist
UnexpectedValueException: internal corruption of phar "<dir>/d/bad.tar" (truncated entry)
