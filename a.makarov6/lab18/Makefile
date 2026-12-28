CC = cc
TARGET = 18_task
ARGS = .

all: $(TARGET)

$(TARGET): 18_task.c
	$(CC) 18_task.c -o $(TARGET)

run: $(TARGET)
	./$(TARGET) $(ARGS)

clean:
	rm -f $(TARGET)
