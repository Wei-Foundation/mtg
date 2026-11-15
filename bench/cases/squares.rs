fn main() {
    let mut squares = [0i64; 10];
    for i in 1..=10i64 {
        squares[(i - 1) as usize] = i * i;
    }
    for i in 0..10 {
        println!("{}", squares[i]);
    }
}
