# grades.py - reads marks and prints a report

def letter_grade(score):
    if score >= 85:
        return "A"
    if score >= 70:
        return "B"
    if score >= 55:
        return "C"
    return "F"

def class_average(marks):
    return sum(marks.values()) / len(marks)

def print_report(marks):
    for name, score in sorted(marks.items()):
        print(f"{name:<12} {score:>3}  {letter_grade(score)}")
    print(f"Average: {class_average(marks):.1f}")

def load_marks(path):
    marks = {}
    with open(path) as f:
        for line in f:
            name, score = line.split(",")
            marks[name.strip()] = int(score)
    return marks

if __name__ == "__main__":
    print_report(load_marks("marks.csv"))
