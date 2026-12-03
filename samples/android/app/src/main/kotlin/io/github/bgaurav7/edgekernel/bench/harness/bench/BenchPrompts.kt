package io.github.bgaurav7.edgekernel.bench.harness.bench

object BenchPrompts {
    const val SHORT = "Explain the water cycle in detail."
    val LONG = """
The history of computing begins in the early 19th century with Charles Babbage's Difference Engine, designed to tabulate polynomial functions. Ada Lovelace, often regarded as the first programmer, wrote algorithms intended for this machine. In the 20th century, Alan Turing formalised the concept of computation with the Turing machine, a theoretical model that underpins all modern computers. During World War II, Colossus was built at Bletchley Park to break Enigma codes, while ENIAC, completed in 1945 at the University of Pennsylvania, became one of the first general-purpose electronic computers. The transistor, invented at Bell Labs in 1947, replaced vacuum tubes and enabled miniaturisation. The integrated circuit, developed by Jack Kilby and Robert Noyce in the late 1950s, allowed thousands of transistors on a single chip. Intel released the 4004 microprocessor in 1971, marking the beginning of the microprocessor era. The personal computer revolution of the 1970s and 1980s, led by Apple and IBM, brought computing to homes and offices. The World Wide Web, invented by Tim Berners-Lee in 1989, transformed the internet into a global information network. The rise of mobile computing in the 2000s, culminating in the iPhone in 2007, put powerful computers in pockets worldwide. Deep learning breakthroughs in the 2010s, enabled by GPUs and large datasets, led to modern AI systems.

Given this history, what do you think will be the most important computing advancement of the next decade?""".trimIndent()

    fun approxTokens(prompt: String): Int = prompt.split(" ").size
}
