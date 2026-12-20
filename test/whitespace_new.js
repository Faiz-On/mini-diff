function totalPrice(cart) {
    let sum = 0;   
    for (const item of cart) {
        sum  +=  item.price * item.qty;
    }
    return sum;
}

function applyDiscount(sum, percent) {
	return sum - sum * percent / 100;  
}

console.log(applyDiscount(totalPrice(cart), 15));
