--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ReflectionObject's __toString heads with the object and lists its dynamic properties
--FILE--
<?php
#[AllowDynamicProperties]
class Bag {
    public $declared = 1;
}
$bag = new Bag();
$bag->zeta = 1;
$bag->alpha = 2;
$bag->{'with space'} = 3;
$strip = fn($s) => preg_replace('/@@ .*$/m', '@@ FILE', $s);
echo $strip(new ReflectionObject($bag));
echo $strip(new ReflectionObject(new Bag()));
echo $strip(new ReflectionObject(new ArrayObject()));
?>
--EXPECT--
Object of class [ <user> class Bag ] {
  @@ FILE

  - Constants [0] {
  }

  - Static properties [0] {
  }

  - Static methods [0] {
  }

  - Properties [1] {
    Property [ public $declared = 1 ]
  }

  - Dynamic properties [3] {
    Property [ <dynamic> public $zeta ]
    Property [ <dynamic> public $alpha ]
    Property [ <dynamic> public $with space ]
  }

  - Methods [0] {
  }
}
Object of class [ <user> class Bag ] {
  @@ FILE

  - Constants [0] {
  }

  - Static properties [0] {
  }

  - Static methods [0] {
  }

  - Properties [1] {
    Property [ public $declared = 1 ]
  }

  - Dynamic properties [0] {
  }

  - Methods [0] {
  }
}
Object of class [ <internal:SPL> <iterateable> class ArrayObject implements IteratorAggregate, Traversable, ArrayAccess, Serializable, Countable ] {

  - Constants [2] {
    Constant [ public int STD_PROP_LIST ] { 1 }
    Constant [ public int ARRAY_AS_PROPS ] { 2 }
  }

  - Static properties [0] {
  }

  - Static methods [0] {
  }

  - Properties [0] {
  }

  - Dynamic properties [0] {
  }

  - Methods [25] {
    Method [ <internal:SPL, ctor> public method __construct ] {

      - Parameters [3] {
        Parameter #0 [ <optional> object|array $array = [] ]
        Parameter #1 [ <optional> int $flags = 0 ]
        Parameter #2 [ <optional> string $iteratorClass = ArrayIterator::class ]
      }
    }

    Method [ <internal:SPL, prototype ArrayAccess> public method offsetExists ] {

      - Parameters [1] {
        Parameter #0 [ <required> mixed $key ]
      }
      - Tentative return [ bool ]
    }

    Method [ <internal:SPL, prototype ArrayAccess> public method offsetGet ] {

      - Parameters [1] {
        Parameter #0 [ <required> mixed $key ]
      }
      - Tentative return [ mixed ]
    }

    Method [ <internal:SPL, prototype ArrayAccess> public method offsetSet ] {

      - Parameters [2] {
        Parameter #0 [ <required> mixed $key ]
        Parameter #1 [ <required> mixed $value ]
      }
      - Tentative return [ void ]
    }

    Method [ <internal:SPL, prototype ArrayAccess> public method offsetUnset ] {

      - Parameters [1] {
        Parameter #0 [ <required> mixed $key ]
      }
      - Tentative return [ void ]
    }

    Method [ <internal:SPL> public method append ] {

      - Parameters [1] {
        Parameter #0 [ <required> mixed $value ]
      }
      - Tentative return [ void ]
    }

    Method [ <internal:SPL> public method getArrayCopy ] {

      - Parameters [0] {
      }
      - Tentative return [ array ]
    }

    Method [ <internal:SPL, prototype Countable> public method count ] {

      - Parameters [0] {
      }
      - Tentative return [ int ]
    }

    Method [ <internal:SPL> public method getFlags ] {

      - Parameters [0] {
      }
      - Tentative return [ int ]
    }

    Method [ <internal:SPL> public method setFlags ] {

      - Parameters [1] {
        Parameter #0 [ <required> int $flags ]
      }
      - Tentative return [ void ]
    }

    Method [ <internal:SPL> public method asort ] {

      - Parameters [1] {
        Parameter #0 [ <optional> int $flags = SORT_REGULAR ]
      }
      - Tentative return [ true ]
    }

    Method [ <internal:SPL> public method ksort ] {

      - Parameters [1] {
        Parameter #0 [ <optional> int $flags = SORT_REGULAR ]
      }
      - Tentative return [ true ]
    }

    Method [ <internal:SPL> public method uasort ] {

      - Parameters [1] {
        Parameter #0 [ <required> callable $callback ]
      }
      - Tentative return [ true ]
    }

    Method [ <internal:SPL> public method uksort ] {

      - Parameters [1] {
        Parameter #0 [ <required> callable $callback ]
      }
      - Tentative return [ true ]
    }

    Method [ <internal:SPL> public method natsort ] {

      - Parameters [0] {
      }
      - Tentative return [ true ]
    }

    Method [ <internal:SPL> public method natcasesort ] {

      - Parameters [0] {
      }
      - Tentative return [ true ]
    }

    Method [ <internal:SPL, prototype Serializable> public method unserialize ] {

      - Parameters [1] {
        Parameter #0 [ <required> string $data ]
      }
      - Tentative return [ void ]
    }

    Method [ <internal:SPL, prototype Serializable> public method serialize ] {

      - Parameters [0] {
      }
      - Tentative return [ string ]
    }

    Method [ <internal:SPL> public method __serialize ] {

      - Parameters [0] {
      }
      - Tentative return [ array ]
    }

    Method [ <internal:SPL> public method __unserialize ] {

      - Parameters [1] {
        Parameter #0 [ <required> array $data ]
      }
      - Tentative return [ void ]
    }

    Method [ <internal:SPL, prototype IteratorAggregate> public method getIterator ] {

      - Parameters [0] {
      }
      - Tentative return [ Iterator ]
    }

    Method [ <internal:SPL> public method exchangeArray ] {

      - Parameters [1] {
        Parameter #0 [ <required> object|array $array ]
      }
      - Tentative return [ array ]
    }

    Method [ <internal:SPL> public method setIteratorClass ] {

      - Parameters [1] {
        Parameter #0 [ <required> string $iteratorClass ]
      }
      - Tentative return [ void ]
    }

    Method [ <internal:SPL> public method getIteratorClass ] {

      - Parameters [0] {
      }
      - Tentative return [ string ]
    }

    Method [ <internal:SPL> public method __debugInfo ] {

      - Parameters [0] {
      }
      - Tentative return [ array ]
    }
  }
}
