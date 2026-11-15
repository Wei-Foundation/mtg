fn div(a: i64, b: i64) -> Result<i64, i64> {
    if b == 0 { Err(-1) } else { Ok(a / b) }
}

fn safe(a: i64, b: i64) -> Result<i64, i64> {
    let v = div(a, b)?;
    Ok(v + 100)
}

fn main() {
    match safe(20, 4) {
        Ok(v) => println!("{}", v),
        Err(e) => println!("{}", e),
    }
}
