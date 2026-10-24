import socket

server = socket.socket()
server.bind(('localhost', 4001))
server.listen(5)

products = {
    'A': [100, 10],
    'B': [500, 30],
    'C': [1000, 5]
}

oid = 1

while True:
    conn, addr = server.accept()

    conn.recv(1024)

    cat = "Registration successful.\nSelect product\n" + str(products)
    conn.sendall(cat.encode())

    orders = conn.recv(1024).decode().split()

    tot = 0
    success = True
    message = []

    # orders should be: A 2 B 3 C 1
    for i in range(0, len(orders), 2):
        item = orders[i]
        qty = int(orders[i + 1])

        # Check whether product exists
        if item not in products:
            message.append(f"Invalid product: {item}")
            success = False
            break

        # Check whether quantity is valid
        if qty <= 0:
            message.append(f"Invalid quantity for {item}")
            success = False
            break

        # Check inventory
        if products[item][1] < qty:
            message.append(
                f"Insufficient stock for {item}. "
                f"Available: {products[item][1]}"
            )
            success = False
            break

        # Calculate price
        tot += products[item][0] * qty

    if success:
        # Deduct inventory only after the entire order is validated
        for i in range(0, len(orders), 2):
            item = orders[i]
            qty = int(orders[i + 1])

            products[item][1] -= qty

        response = (
            f"Amount payable: {tot}\n"
            f"Ordered successfully (COD), ID: {oid}"
        )

        print(f"Updated Inventory: {products}")
        oid += 1

    else:
        response = "Order failed:\n" + "\n".join(message)

    conn.sendall(response.encode())
    conn.close()
